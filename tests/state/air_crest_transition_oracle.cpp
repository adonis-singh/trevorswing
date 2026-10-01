// Oracle test of TransitionWallRunTopCrest 0x1129d30 (port/state/air_crest.cpp): the original from Spider-Man2.exe
// with the jump data constructors and setters running for real and the button cache, traversal config, table rows,
// tracker momentum, tracker setters and the state request patched to logging stubs, against the port with
// TopCrestCalls logging the same way, on random ledges, speeds, tables and configs. Compares the result and the call
// logs, which hold the request's jump data (the bytes the original leaves unwritten masked). Needs the game files.
// Usage: state_air_crest_transition_oracle <recordings> <test set> [cases]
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
float near(Rng& r, float at, float lo, float hi) {
  if (r.chance(10)) return at;
  if (r.chance(5)) return std::nextafter(at, r.chance(50) ? INFINITY : -INFINITY);
  return pick(r, lo, hi);
}

enum Call : uint32_t { kPressed, kConfig, kRow, kMomentum, kRequest, kRelease, kF3d0, kF3d4, kF3d8, kJump, kE38,
                       kConsume };

constexpr uint32_t kJumpHash = 0xd69724b0;

struct Ctx {
  std::vector<uint8_t> log[2];
  uint8_t req[2][0xb0] = {};
  const void* ssmVtable[0x20] = {};
  alignas(16) uint8_t tm[0x800] = {}, cache[0x300] = {}, ssm[0xe40] = {}, cfgBase[0x200] = {};
  uint8_t btn[8] = {}, trk[8] = {}, cfg80[8] = {};
  TopCrestRow rows[8] = {};
  const void* cls = nullptr;
  bool pressed = false, ok = false;
  float momentum = 0.0f;
  TopCrestConfig& cfg() { return *reinterpret_cast<TopCrestConfig*>(cfgBase + 0xf0); }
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

void log_request(int who, const void* p) {
  uint8_t d[0xb0];
  std::memcpy(d, p, sizeof d);
  for (size_t b : {0x1d, 0x1e, 0x1f, 0x20, 0x23, 0x93, 0x9b, 0xab}) d[b] = 0;
  d[0x9a] &= 3;
  std::memcpy(c.req[who], d, sizeof d);
  call(who, kRequest), put_bytes(who, d, sizeof d);
}

// The original's side.
MSABI bool s_pressed(void* btn, uint32_t hash, float w, uint64_t a4, uint64_t a5) {
  need(btn == c.btn);
  call(1, kPressed), val(1, hash), val(1, w), val(1, uint8_t(a4)), val(1, uint8_t(a5));
  return c.pressed;
}
MSABI const uint8_t* s_config(void* p) {
  need(p == c.cfg80);
  call(1, kConfig);
  return c.cfgBase;
}
MSABI const TopCrestRow* s_row(void* cfg, uint32_t i) {
  need(cfg == &c.cfg() && i < 8);
  call(1, kRow), val(1, i);
  return &c.rows[i];
}
MSABI float s_momentum(void* trk) {
  need(trk == c.trk);
  call(1, kMomentum);
  return c.momentum;
}
MSABI bool s_request(void* ssm, const void* cls, const void* data) {
  need(ssm == c.ssm && cls == c.cls);
  log_request(1, data);
  return c.ok;
}
MSABI void s_release(void* trk, float a, float b) {
  need(trk == c.trk);
  call(1, kRelease), val(1, a), val(1, b);
}
MSABI void s_f3d0(void* trk, float x) {
  need(trk == c.trk);
  call(1, kF3d0), val(1, x);
}
MSABI void s_f3d4(void* trk, float x) {
  need(trk == c.trk);
  call(1, kF3d4), val(1, x);
}
MSABI void s_f3d8(void* trk, float x) {
  need(trk == c.trk);
  call(1, kF3d8), val(1, x);
}
MSABI void s_jump(void* trk, float a, float b) {
  need(trk == c.trk);
  call(1, kJump), val(1, a), val(1, b);
}
MSABI void s_consume(void* btn, uint32_t hash, float w, uint64_t a4, uint64_t a5) {
  need(btn == c.btn);
  call(1, kE38), val(1, uint8_t(0));
  call(1, kConsume), val(1, hash), val(1, w), val(1, uint8_t(a4)), val(1, uint8_t(a5));
}

struct Port final : TopCrestCalls {
  bool Pressed() override {
    call(0, kPressed), val(0, kJumpHash), val(0, 0.25f), val(0, uint8_t(0)), val(0, uint8_t(0));
    return c.pressed;
  }
  const TopCrestConfig& Config() override {
    call(0, kConfig);
    return c.cfg();
  }
  const TopCrestRow& Row(uint32_t i) override {
    call(0, kRow), val(0, i);
    return c.rows[i];
  }
  float TrackerMomentum() override {
    call(0, kMomentum);
    return c.momentum;
  }
  bool Request(const OverLedgeData& d) override {
    log_request(0, &d);
    return c.ok;
  }
  void ReleaseBlend(float a, float b) override { call(0, kRelease), val(0, a), val(0, b); }
  void SetF3d0(float x) override { call(0, kF3d0), val(0, x); }
  void SetF3d4(float x) override { call(0, kF3d4), val(0, x); }
  void SetF3d8(float x) override { call(0, kF3d8), val(0, x); }
  void JumpBlend(float a, float b) override { call(0, kJump), val(0, a), val(0, b); }
  bool HeroE38() override { return c.ssm[0xe38] != 0; }
  void ConsumeJump() override {
    call(0, kE38), val(0, uint8_t(0));
    call(0, kConsume), val(0, kJumpHash), val(0, 0.0f), val(0, uint8_t(0)), val(0, uint8_t(0));
  }
};

template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"state_air_crest_transition_oracle"};
  Rng r(1);

  o.exe.patch_jump(0x1056720, (const void*)&s_pressed);
  o.exe.patch_jump(0x107dd60, (const void*)&s_config);
  o.exe.patch_jump(0x1fd18d0, (const void*)&s_row);
  o.exe.patch_jump(0xf2f7b0, (const void*)&s_momentum);
  o.exe.patch_jump(0xf33110, (const void*)&s_release);
  o.exe.patch_jump(0xf332d0, (const void*)&s_f3d0);
  o.exe.patch_jump(0xf32840, (const void*)&s_f3d4);
  o.exe.patch_jump(0xf32890, (const void*)&s_f3d8);
  o.exe.patch_jump(0xf33280, (const void*)&s_jump);
  o.exe.patch_jump(0x1056b90, (const void*)&s_consume);
  c.cls = &o.exe.ref<uint8_t>(0xb25f8c0);
  c.ssmVtable[0x50 / 8] = (const void*)&s_request;
  put<uint64_t>(c.ssm, uint64_t(c.ssmVtable));
  put<uint64_t>(c.tm + 0x50, uint64_t(c.ssm));
  put<uint64_t>(c.tm + 0x60, uint64_t(c.btn));
  put<uint64_t>(c.tm + 0x658, uint64_t(c.cache));
  put<uint64_t>(c.cache + 0x80, uint64_t(c.cfg80));
  put<uint64_t>(c.cache + 0x250, uint64_t(c.trk));
  uint32_t& typeId = o.exe.ref<uint32_t>(0xb24762c);
  auto o_fn = o.fn<MSABI bool (*)(void*, const LedgeRef*, float, uint64_t)>(0x1129d30);

  int n_skip = 0, n_rows = 0, n_flat = 0, n_req = 0, n_ok = 0, n_e38 = 0;
  for (int i = 0; i < n; ++i) {
    c.pressed = r.chance(70);
    const bool force = r.chance(50);
    c.ok = r.chance(80);
    c.ssm[0xe38] = uint8_t(r.chance(70) ? 0 : r.next());
    typeId = uint32_t(r.next());

    LedgeRef ref;
    for (size_t b = 0; b < sizeof ref; ++b) reinterpret_cast<uint8_t*>(&ref)[b] = uint8_t(r.next());
    const float heroY = pick(r, -20, 80);
    ref.point = {r.uni(-100, 100), r.chance(10) ? heroY : heroY + pick(r, -2, 4), r.uni(-100, 100)};
    const float yaw = r.uni(-3.2f, 3.2f), pitch = r.chance(70) ? 0.0f : r.uni(-0.8f, 0.8f);
    ref.normal = r.chance(3) ? Vec3{ext(r), ext(r), ext(r)}
                             : Vec3{std::cos(yaw) * std::cos(pitch), std::sin(pitch), std::sin(yaw) * std::cos(pitch)};
    if (r.chance(5)) ref.normal = {r.uni(-0.01f, 0.01f), r.chance(50) ? 1.0f : -1.0f, r.uni(-0.01f, 0.01f)};
    ref.t = pick(r, 0, 1);
    ref.flag = uint8_t(r.chance(50) ? 0 : r.next());
    const float speed = pick(r, 0, 40);

    TopCrestConfig& cfg = c.cfg();
    for (size_t b = 0; b < sizeof c.cfgBase; ++b) c.cfgBase[b] = uint8_t(r.next());
    cfg.rows = r.chance(10) ? 0 : uint32_t(1 + r.next() % 6);
    float key = r.uni(-5, 10);
    for (uint32_t j = 0; j < 8; ++j) {
      for (size_t b = 0; b < sizeof c.rows[j]; ++b) reinterpret_cast<uint8_t*>(&c.rows[j])[b] = uint8_t(r.next());
      c.rows[j].momentum = r.chance(3) ? ext(r) : key;
      key += r.chance(15) ? (r.chance(50) ? 0.0f : 5e-5f) : r.uni(0, 15);
      c.rows[j].maxGain = pick(r, 0, 20);
      c.rows[j].target = pick(r, 0, 60);
      c.rows[j].minSpeed = pick(r, 0, 40);
    }
    const TopCrestRow& at = c.rows[r.next() % 8];
    c.momentum = near(r, at.momentum, -10, 80);
    cfg.speedLo = pick(r, 0, 40);
    cfg.speedHi = r.chance(10) ? cfg.speedLo + (r.chance(50) ? 0.0f : 5e-5f) : pick(r, 0, 60);
    cfg.riseLo = pick(r, -1, 4);
    cfg.riseHi = pick(r, -1, 4);
    cfg.timeLo = r.chance(3) ? 0.0f : pick(r, 0.05f, 1.5f);
    cfg.timeHi = pick(r, 0.05f, 1.5f);
    cfg.height = pick(r, -1, 3);
    cfg.jumpGravity = pick(r, 0, 60);
    cfg.f38 = pick(r, -2, 2);

    for (int who = 0; who < 2; ++who) c.log[who].clear(), std::memset(c.req[who], 0, 0xb0);
    put<float>(c.tm + 0x714, heroY);
    const bool want = o_fn(c.tm, &ref, speed, force ? 1 + r.next() % 255 : 0);
    Port port;
    const bool got = TransitionWallRunTopCrest(heroY, ref, speed, force, typeId, port);
    k.eq_u32(got, want, "0x1129d30 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1129d30 calls", i);
    if (std::memcmp(c.req[0], c.req[1], 0xb0))
      for (int b = 0; b < 0xb0; ++b)
        if (c.req[0][b] != c.req[1][b]) {
          std::fprintf(stderr, "  case %d: jump data first differs at +%#x\n", i, b);
          break;
        }

    if (!c.pressed && !force) { n_skip++; continue; }
    n_rows += cfg.rows > 1;
    n_flat += std::fabs(cfg.speedHi - cfg.speedLo) <= 1e-4f;
    n_req++;
    n_ok += c.ok;
    n_e38 += c.ok && c.ssm[0xe38];
  }
  std::fprintf(stderr, "0x1129d30: %d not pressed, %d requests (%d with 2+ rows, %d flat speed ramps), %d accepted "
               "(%d with +0xe38)\n", n_skip, n_req, n_rows, n_flat, n_ok, n_e38);
  return k.report();
}
