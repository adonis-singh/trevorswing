// Oracle test of the wall run receiver's animation part 0x1420730 (port/wallrun/recv_anim.cpp): the original from
// Spider-Man2.exe with the yaw 0x1413d20 and SpringStep 0x3113210 running for real and its engine calls patched
// to logging stubs, against ReceiverAnim with WallRunAnimCalls logging the same way, on random receiver states,
// movers, volumes and graph answers. Compares the state, the call logs and the clip message's bytes.
// Needs the game files. Usage: wallrun_recv_anim_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <vector>

#include "msm2/wallrun.h"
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
  template <class T, size_t N>
  T pick(const T (&v)[N]) {
    return v[next() % N];
  }
};

enum Call : uint32_t { kRestart, kSetVar, kSetVarInt, kDt, kVol, kRequest, kFlag, kMessage, kRoot, kRate };

struct Ctx {
  const uint8_t* base = nullptr;
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t cache[0x100] = {}, graph[0x10] = {}, mover[0x450] = {}, inst[0x10] = {}, vol_obj[0x10] = {};
  alignas(16) uint8_t msg[2][0x140] = {};
  alignas(16) Vec3 pos{};
  uint32_t actor_id = 0x1234;
  float dt = 0, root = 0;
  bool vol = false, vol_ok = false, found = false;
  float vol_out[5] = {};
} rc;

std::span<const uint8_t> span_of(const void* p, size_t n) { return {static_cast<const uint8_t*>(p), n}; }
void need(bool ok) {
  if (!ok) std::abort();
}
void put(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  rc.log[who].insert(rc.log[who].end(), b, b + n);
}
template <class T>
void val(int who, T v) {
  put(who, &v, sizeof v);
}
void call(int who, Call c) { val(who, uint32_t(c)); }
bool vol_spring(float* a, float* b, float* c, float* d, float* e) {
  if (!rc.vol || !rc.vol_ok) return false;
  *a = rc.vol_out[0], *b = rc.vol_out[1], *c = rc.vol_out[2], *d = rc.vol_out[3], *e = rc.vol_out[4];
  return true;
}
void message(uint8_t* m, uint8_t side) {
  m[0x138] = side;
  uint64_t f;
  for (int off : {0x08, 0x18}) std::memcpy(&f, m + off, 8), f |= 0x200, std::memcpy(m + off, &f, 8);
}

struct Port final : WallRunAnimCalls {
  void Restart() override { call(0, kRestart); }
  void SetVar(uint32_t h, float v) override { call(0, kSetVar), val(0, h), val(0, v); }
  void SetVarInt(uint32_t h, int32_t v) override { call(0, kSetVarInt), val(0, h), val(0, v); }
  Vec3 MoverVelocity() override {
    float p[3], a[3], b[3], dt;
    std::memcpy(p, rc.mover + 0x2d4, 12), std::memcpy(a, rc.mover + 0x3c4, 12), std::memcpy(b, rc.mover + 0x304, 12);
    std::memcpy(&dt, rc.mover + 0x44c, 4);
    const sf inv = sf(0.0f) < sf(dt) ? sf(1.0f) / sf(dt) : sf(0.0f);
    return {float(((sf(p[0]) - a[0]) - b[0]) * inv), float(((sf(p[1]) - a[1]) - b[1]) * inv),
            float(((sf(p[2]) - a[2]) - b[2]) * inv)};
  }
  float StateDt() override { return call(0, kDt), rc.dt; }
  bool VolumeSpring(float* a, float* b, float* c, float* d, float* e) override {
    return call(0, kVol), vol_spring(a, b, c, d, e);
  }
  bool Request(uint32_t anim) override { return call(0, kRequest), val(0, anim), rc.found; }
  void SetInstanceFlag(uint32_t h) override { call(0, kFlag), val(0, h); }
  void ClipMessage(uint8_t side) override { call(0, kMessage), message(rc.msg[0], side); }
  float RootSpeed() override { return call(0, kRoot), rc.root; }
  void SetRate(float r) override { call(0, kRate), val(0, r); }
};

// The original's side.
MSABI void s_restart(void* g, uint32_t layer) { need(g == rc.graph && layer == 0), call(1, kRestart); }
MSABI void s_setvar(void* g, uint32_t h, float v) { need(g == rc.graph), call(1, kSetVar), val(1, h), val(1, v); }
MSABI void s_setvarint(void* g, uint32_t h, int32_t v) { need(g == rc.graph), call(1, kSetVarInt), val(1, h), val(1, v); }
MSABI float s_dt(void*) { return call(1, kDt), rc.dt; }
MSABI const Vec3* s_pos(void*) { return &rc.pos; }
MSABI void* s_vol(const Vec3* p) { return need(p == &rc.pos), call(1, kVol), rc.vol ? rc.vol_obj : nullptr; }
MSABI bool s_vol_spring(void* v, float* a, float* b, float* c, float* d, float* e) {
  return need(v == rc.vol_obj), vol_spring(a, b, c, d, e);
}
MSABI void* s_request(void* g, uint32_t* h, uint32_t anim, uint64_t z, float blend, uint64_t z2) {
  need(g == rc.graph && z == 0 && blend == -1.0f && z2 == 0);
  call(1, kRequest), val(1, anim);
  *h = 0x77;
  return h;
}
MSABI void* s_lookup(const void* reg, uint32_t h) {
  need(uint32_t(static_cast<const uint8_t*>(reg) - rc.base) == 0xba9da60 && h == 0x77);
  return rc.found ? rc.inst : nullptr;
}
MSABI void s_flag(void* in, uint32_t h, uint8_t on) { need(in == rc.inst && on == 1), call(1, kFlag), val(1, h); }
MSABI const uint32_t* s_actor_id(void*, void*) { return &rc.actor_id; }
MSABI void* s_message(const void* list, uint32_t hash, uint32_t id) {
  need(uint32_t(static_cast<const uint8_t*>(list) - rc.base) == 0xbb51c20 && hash == 0xd6f66c29 && id == rc.actor_id);
  call(1, kMessage);
  return rc.msg[1];
}
MSABI float s_root(void* g) { return need(g == rc.graph), call(1, kRoot), rc.root; }
MSABI void s_rate(void* g, float r, uint32_t layer) {
  need(g == rc.graph && layer == 0), call(1, kRate), val(1, r);
}

template <class T>
void at(uint8_t* p, size_t off, const T& v) {
  std::memcpy(p + off, &v, sizeof v);
}
Vec3 unit(Rng& r) { return Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)}); }

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"wallrun_recv_anim_oracle"};
  Rng r(1);
  rc.base = reinterpret_cast<const uint8_t*>(o.exe.base);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x28cb150, (const void*)&s_restart}, {0x28cebc0, (const void*)&s_setvar},   {0x28ceaf0, (const void*)&s_setvarint},
      {0x29ba820, (const void*)&s_dt},      {0x29ba760, (const void*)&s_pos},      {0x145e650, (const void*)&s_vol},
      {0x145ea30, (const void*)&s_vol_spring}, {0x28c7080, (const void*)&s_request}, {0x28b6720, (const void*)&s_lookup},
      {0x28db0d0, (const void*)&s_flag},    {0x29ba730, (const void*)&s_actor_id}, {0x2a3eea0, (const void*)&s_message},
      {0x28cc530, (const void*)&s_root},    {0x28ce590, (const void*)&s_rate},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  auto o_anim = o.fn<MSABI void (*)(void*)>(0x1420730);
  at(rc.cache, 0x50, (uint64_t)rc.graph);
  at(rc.cache, 0xf8, (uint64_t)rc.mover);

  const uint32_t clips[] = {0u, 0x3397cc6au, 0xf5b6c18du, 0xfb9fceeu};
  const float big[] = {1e30f, std::nanf(""), -0.0f};
  int n_spring = 0, n_request = 0, n_vol = 0;
  for (int i = 0; i < n; ++i) {
    alignas(16) WallRunRemote a;
    for (size_t j = 0; j < sizeof a; ++j) reinterpret_cast<uint8_t*>(&a)[j] = uint8_t(r.next());
    a.cache = (uint64_t)rc.cache;
    a.anim_cur = r.pick(clips), a.anim_hash = r.pick(clips), a.anim_first = r.pick(clips);
    a.side_cur = r.chance(80) ? uint32_t(r.next() % 2) : uint32_t(r.next());
    a.side_left = r.chance(80) ? uint32_t(r.next() % 2) : uint32_t(r.next());
    a.clip_phase = r.chance(60) ? r.pick(big) : r.uni(-0.5f, 1.5f);
    a.rate = r.chance(50) ? 0.0f : r.uni(-1.0f, 2.0f);
    const Vec3 nrm = Norm({r.uni(-1, 1), r.chance(70) ? 0.0f : r.uni(-0.3f, 0.3f), r.uni(-1, 1)});
    a.normal = nrm;
    a.vel_dir = r.chance(90) ? Norm(Vec3{-nrm.z, r.uni(-1, 1), nrm.x}) : unit(r);
    a.speed = r.uni(0, 20);
    a.f1dc = r.chance(70) ? -101.0f : r.uni(-200.0f, 20.0f);
    a.anim_started = uint8_t(r.next() % 2), a.f1f6 = uint8_t(r.next() % 2), a.f1e3 = uint8_t(r.next() % 2);
    a.spring = r.chance(30) ? r.pick(big) : r.uni(-180.0f, 180.0f);
    a.spring_vel = r.chance(30) ? 0.0f : r.uni(-200.0f, 200.0f);
    alignas(16) WallRunRemote b = a;

    const Vec3 p = {r.uni(-50, 50), r.uni(-50, 50), r.uni(-50, 50)};
    const Vec3 step = unit(r) * r.uni(0, 0.5f), plat = r.chance(70) ? Vec3{} : unit(r) * r.uni(0, 0.2f);
    at(rc.mover, 0x2d4, p), at(rc.mover, 0x3c4, p - step - plat), at(rc.mover, 0x304, plat);
    at(rc.mover, 0x44c, r.chance(10) ? (r.chance(50) ? 0.0f : -0.01f) : r.uni(0.001f, 0.1f));
    rc.dt = r.chance(5) ? 0.0f : r.uni(0.001f, 0.1f);
    rc.vol = r.chance(30), rc.vol_ok = r.chance(70);
    rc.vol_out[0] = r.uni(-10.0f, 0.0f), rc.vol_out[1] = r.uni(-20.0f, 0.0f), rc.vol_out[2] = r.uni(0.0f, 720.0f);
    rc.vol_out[3] = r.uni(-120.0f, 0.0f), rc.vol_out[4] = r.chance(10) ? rc.vol_out[3] : r.uni(0.0f, 120.0f);
    rc.found = r.chance(85);
    rc.root = r.chance(10) ? 0.0f : r.uni(0.5f, 10.0f);
    for (auto& m : rc.msg) std::memset(m, 0xa5, sizeof m);
    n_spring += std::islessgreater(a.spring, 1e30f), n_request += a.anim_cur != a.anim_hash, n_vol += rc.vol && rc.vol_ok;

    for (int who = 0; who < 2; ++who) rc.log[who].clear();
    static Port port;
    o_anim(&a);
    ReceiverAnim(b, port);
    k.eq_bytes(span_of(&b, sizeof b), span_of(&a, sizeof a), "0x1420730 state", i);
    k.eq_bytes(rc.log[0], rc.log[1], "0x1420730 calls", i);
    k.eq_bytes(span_of(rc.msg[0], sizeof rc.msg[0]), span_of(rc.msg[1], sizeof rc.msg[1]), "0x1420730 clip message", i);
  }
  std::fprintf(stderr, "0x1420730: %d springs, %d clip changes, %d volumes\n", n_spring, n_request, n_vol);
  return k.report();
}
