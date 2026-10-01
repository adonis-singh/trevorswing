// Oracle test of HeroTransitionManager vf33 TransitionTraversalDodge 0x1106930 (port/state/traversal_dodge.cpp) on
// random transition manager gates, velocities, camera axes, dodge inputs, web-zip counters and callee answers. The
// original runs from Spider-Man2.exe with the request constructor 0x13882d0, JumpData_SetDirection / SetType, the
// name hash 0x307b620, the counter sum 0x1161fd0 and the math real; the dodge manager direction 0x1085810, hero
// gravity, GetHeroSwingConfig, the tracker limit 0xf2ed10, EntityHandle_FromEntity, the tuning getter 0x107db10, the
// state request and HeroButtonCache_Consume are logging stubs. Compares the result and the call logs, with the
// request bytes. Needs the game files. Usage: state_dodge_transition_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_dodge.h"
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

// No denormals: the game runs with flush-to-zero, so the velocities and axes it computes never are.
float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 4.0f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 10];
}
float val(Rng& r, float a, float b) { return r.chance(5) ? ext(r) : r.uni(a, b); }

enum Call : uint32_t { kDir, kGrav, kLimit, kHandle, kTuning, kRequest, kConsume };

struct Ctx {
  const uint8_t* base = nullptr;
  std::vector<uint8_t> log[2];
  int cnt[8] = {};
  alignas(16) uint8_t tm[0xbc0] = {}, actor[0x10] = {}, ssm[0xe40] = {}, buttons[0x10] = {}, cache[0x300] = {},
                      owner[0x10] = {}, dodgeMgr[0x10] = {}, tracker[0x10] = {}, zipMgr[0x68] = {}, swingCfg[0xf00] = {},
                      travcfg[0x1100] = {};
  const void* ssmVt[0x20] = {};
  Vec3 dirOut;
  bool passDir, ok;
  float grav;
  uint64_t handle = 0x1122334455667788ull;
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T>
void val(int who, T v) {
  put_bytes(who, &v, sizeof v);
}
void call(int who, Call k) {
  val(who, uint32_t(k));
  if (who) c.cnt[k]++;
}
void need(bool ok) {
  if (!ok) std::abort();
}
template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}

Vec3 dirAnswer(const Vec3& in) { return c.passDir ? in : c.dirOut; }
// Bytes the constructors leave unwritten (stack contents in the original) are zeroed.
void logRequest(int who, const void* d) {
  uint8_t b[sizeof(DodgeRequest)];
  std::memcpy(b, d, sizeof b);
  std::memset(b + 0x1d, 0, 4);
  b[0x23] = 0, b[0x93] = 0, b[0x9b] = 0;
  b[0x9a] &= 3;
  call(who, kRequest), put_bytes(who, b, sizeof b);
}

MSABI float* s_dir(void* mgr, float* out, const Vec3* in) {
  need(mgr == c.dodgeMgr);
  call(1, kDir), val(1, *in);
  const Vec3 v = dirAnswer(*in);
  std::memcpy(out, &v, 12);
  return out;
}
MSABI float s_grav(void* actor) { return need(actor == c.actor), call(1, kGrav), c.grav; }
MSABI void* s_swingCfg(void* owner) { return need(owner == c.owner), c.swingCfg; }
MSABI void s_limit(void* trk, float a, float b, float d, uint8_t f) {
  need(trk == c.tracker);
  call(1, kLimit), val(1, a), val(1, b), val(1, d), val(1, f);
}
MSABI void* s_fromEntity(void* out, const void* hero) {
  need(hero == c.tm + 0x40);
  call(1, kHandle);
  std::memcpy(out, &c.handle, 8);
  return out;
}
MSABI void* s_tuning(void* owner) { return need(owner == c.owner), call(1, kTuning), c.travcfg; }
MSABI bool s_request(void* ssm, const void* cls, const void* d) {
  need(ssm == c.ssm && uint32_t((const uint8_t*)cls - c.base) == 0xb2547a0);
  return logRequest(1, d), c.ok;
}
MSABI void s_consume(void* bc, uint32_t hash, float t, uint32_t a, uint8_t b) {
  need(bc == c.buttons);
  call(1, kConsume), val(1, hash), val(1, t), val(1, a), val(1, b);
}

struct Port final : DodgeTransitionCalls {
  Vec3 DodgeDirection(const Vec3& dir) override { return call(0, kDir), val(0, dir), dirAnswer(dir); }
  float JumpGravity() override { return call(0, kGrav), c.grav; }
  void TrackerSpeedLimit() override {
    float b;
    std::memcpy(&b, c.swingCfg + 0xec8, 4);
    call(0, kLimit), val(0, 0.0f), val(0, b), val(0, 1.0f), val(0, uint8_t(0));
  }
  uint64_t HeroHandle() override { return call(0, kHandle), c.handle; }
  const DodgeTuning& Tuning() override {
    call(0, kTuning);
    return *reinterpret_cast<const DodgeTuning*>(c.travcfg + 0x10c8);
  }
  bool Request(const DodgeRequest& r) override { return logRequest(0, &r), c.ok; }
  bool InputHeld() override { return c.ssm[0xe38]; }
  void Consume() override { call(0, kConsume), val(0, 0x5f911068u), val(0, 0.0f), val(0, 0u), val(0, uint8_t(0)); }
};

Vec3 unit(Rng& r) { return Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)}); }
Vec3 rvec(Rng& r, float a) {
  if (r.chance(5)) return {ext(r), ext(r), ext(r)};
  if (r.chance(5)) return {0.0f, 0.0f, 0.0f};
  return {r.uni(-a, a), r.uni(-a, a), r.uni(-a, a)};
}
// A horizontal unit vector at angle a (radians) from (fx, 0, fz).
Vec3 turned(float fx, float fz, float a) {
  return {fx * std::cos(a) - fz * std::sin(a), 0.0f, fx * std::sin(a) + fz * std::cos(a)};
}

void randomize(Rng& r) {
  c.tm[0x802] = uint8_t(r.chance(90) ? 4 | (r.next() & 0xf8) : r.next() & 0xfb);
  put<uint32_t>(c.tm + 0x7c0, (r.chance(5) ? 1u << 14 : 0u) | (r.chance(5) ? 1u << 10 : 0u) | uint32_t(r.next() & 0x3bff));
  put<uint32_t>(c.tm + 0x7d0, (r.chance(5) ? 1u << 9 : 0u) | uint32_t(r.next() & ~(1u << 9)));
  // Camera rows 0 (right) and 2 (forward), mostly level.
  const float yaw = r.uni(-3.2f, 3.2f);
  const Vec3 fwd = r.chance(90) ? turned(0.0f, 1.0f, yaw) : r.chance(70) ? unit(r) : rvec(r, 1);
  const Vec3 right = r.chance(90) ? Vec3{fwd.z, 0.0f, -fwd.x} : r.chance(70) ? unit(r) : rvec(r, 1);
  put(c.tm + 0x720, right);
  put(c.tm + 0x740, fwd);
  // Input: along the forward, within 20 degrees, sideways, behind, or anything.
  static const float buckets[] = {0.0f, 0.2f, 0.35f, 0.3491f, 0.3492f, 1.0f, 1.57f, 2.0f, 2.618f, 2.6181f, 2.9f, 3.14159f};
  const float a = r.chance(70) ? buckets[r.next() % 12] * (r.chance(50) ? 1.0f : -1.0f) : r.uni(-3.2f, 3.2f);
  put(c.tm + 0x790, r.chance(90) ? turned(fwd.x, fwd.z, a) : r.chance(50) ? unit(r) : rvec(r, 1));
  // Velocity: mostly fast, near the camera forward or not; some below the 4 m/s floor.
  const float speed = r.chance(10) ? r.uni(0, 5) : r.uni(3, 30);
  const float va = r.chance(50) ? r.uni(-1.0f, 1.0f) : r.uni(-3.2f, 3.2f);
  const Vec3 h = turned(fwd.x, fwd.z, va);
  const Vec3 v = r.chance(90) ? Vec3{h.x * speed, val(r, -15, 15), h.z * speed} : rvec(r, 30);
  put(c.tm + 0x7a8, v);
  // Web-zip counters at manager +0x48.
  for (int i = 0; i < 3; ++i) put<uint32_t>(c.zipMgr + 0x48 + 4 * i, r.chance(60) ? 0u : uint32_t(r.next() % 3 + 1));
  c.ssm[0xe38] = uint8_t(r.chance(30));
  // Answers.
  c.passDir = r.chance(70), c.dirOut = r.chance(90) ? unit(r) : rvec(r, 1);
  c.grav = r.chance(70) ? r.uni(5, 40) : val(r, -40, 40);
  c.ok = r.chance(60);
  put(c.swingCfg + 0xec8, val(r, 0, 2));
  for (int i = 0; i < 5; ++i) put(c.travcfg + 0x10c8 + 4 * i, val(r, -2, 30));
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"state_dodge_transition_oracle"};
  Rng r(1);
  c.base = reinterpret_cast<const uint8_t*>(o.exe.base);

  const std::pair<uint32_t, const void*> stubs[] = {
      {0x1085810, (const void*)&s_dir},      {0xf2fcf0, (const void*)&s_grav},       {0x107dd00, (const void*)&s_swingCfg},
      {0xf2ed10, (const void*)&s_limit},     {0x34d2ea0, (const void*)&s_fromEntity}, {0x107db10, (const void*)&s_tuning},
      {0x1056b90, (const void*)&s_consume}};
  for (auto& [rva, fn] : stubs) o.exe.patch_jump(rva, fn);
  const uint32_t typeId = 0x5a5a1234;
  o.exe.ref<uint32_t>(0xb25481c) = typeId;
  c.ssmVt[0x50 / 8] = (const void*)&s_request;
  put<uint64_t>(c.ssm, uint64_t(c.ssmVt));
  put<uint64_t>(c.tm + 0x10, uint64_t(c.actor));
  put<uint64_t>(c.tm + 0x50, uint64_t(c.ssm));
  put<uint64_t>(c.tm + 0x60, uint64_t(c.buttons));
  put<uint64_t>(c.tm + 0x658, uint64_t(c.cache));
  put<uint64_t>(c.cache + 0x80, uint64_t(c.owner));
  put<uint64_t>(c.cache + 0x168, uint64_t(c.dodgeMgr));
  put<uint64_t>(c.cache + 0x250, uint64_t(c.tracker));
  put<uint64_t>(c.cache + 0x260, uint64_t(c.zipMgr));
  auto o_dodge = o.fn<MSABI bool (*)(void*, const void*)>(0x1106930);

  int n_true = 0;
  for (int i = 0; i < n; ++i) {
    randomize(r);
    for (int who = 0; who < 2; ++who) c.log[who].clear();
    const bool want = o_dodge(c.tm, c.tm + 0x40);
    static Port port;
    const bool got = TransitionTraversalDodge(*reinterpret_cast<const TransitionManager*>(c.tm),
                                              *reinterpret_cast<const zip::WebZipManager*>(c.zipMgr + 0x48), typeId, port);
    k.eq_u32(got, want, "0x1106930 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1106930 calls", i);
    n_true += want;
  }
  std::fprintf(stderr, "0x1106930: %d cases, %d true; calls: %d directions, %d gravities, %d speed limits, %d requests, "
               "%d consumes\n", n, n_true, c.cnt[kDir], c.cnt[kGrav], c.cnt[kLimit], c.cnt[kRequest], c.cnt[kConsume]);
  return k.report();
}
