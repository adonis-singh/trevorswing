// Oracle test of HeroStateTraversalDodgeLocal OnEnter 0x1388420, OnExit 0x13884f0 and vf50 0x1388550
// (port/state/traversal_dodge.cpp): the originals from Spider-Man2.exe with JumpLocal OnEnter 0x12e82d0, OnExit
// 0x12e8050, vf50 0x12ed3b0 and Tracker_SetFallMode 0xf329f0 patched to stubs, and the tails 0x11620e0 (HeroWebZipManager) and 0xf41820
// (SwingPointHunter) running for real, against the port on random drivers, requests and managers. Compares the
// driver (0x3d0 bytes), the manager, HeroCameraManager +0x14c..+0x15b, hunter +0xfa84, the velocity and the call
// logs. Needs the game files.
// Usage: state_dodge_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_dodge.h"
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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.6f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 10];
}

enum Call : uint32_t { kJumpEnter, kJumpExit, kFallMode };

constexpr size_t kDrv = 0x3d0, kHunter = 0xfa90;

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t drv[kDrv] = {}, cache[0x300] = {}, cam[0x200] = {}, mgr[0x68] = {}, tracker[0x10] = {};
  alignas(16) uint8_t request[0xd0] = {};
  std::vector<uint8_t> hunter = std::vector<uint8_t>(kHunter);
  // What the stubbed JumpLocal OnEnter writes: the driver range it shares with the dodge.
  alignas(16) uint8_t baseWrites[kDrv - 0x340] = {};
  const void* next = nullptr;
  float jumpVel[3] = {};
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

MSABI void s_jump_enter(void* drv, const void* request) {
  need(drv == c.drv && request == c.request);
  call(1, kJumpEnter);
  std::memcpy(c.drv + 0x340, c.baseWrites, sizeof c.baseWrites);
}
MSABI void s_jump_exit(void* drv, const void* next) {
  need(drv == c.drv && next == c.next);
  call(1, kJumpExit);
}
MSABI float* s_jump_vel(void* drv, float* out) {
  need(drv == c.drv);
  std::memcpy(out, c.jumpVel, 12);
  return out;
}
MSABI void s_fall_mode(void* tracker, uint64_t mode, uint64_t arg, uint64_t flip) {
  need(tracker == c.tracker);
  call(1, kFallMode), val(1, uint32_t(mode)), val(1, uint32_t(arg)), val(1, uint8_t(flip));
}

struct Port final : DodgeEnterCalls, DodgeLeaveCalls {
  bool hasCam = false, hasHunter = false;
  void JumpOnEnter() override {
    call(0, kJumpEnter);
    std::memcpy(c.drv + 0x340, c.baseWrites, sizeof c.baseWrites);
  }
  void TrackerFallMode0() override { call(0, kFallMode), val(0, 0u), val(0, 0u), val(0, uint8_t(0)); }
  zip::WebZipManager& ZipManager() override { return *reinterpret_cast<zip::WebZipManager*>(c.mgr + 0x48); }
  void JumpOnExit() override { call(0, kJumpExit); }
  void CameraHintClear() override {
    if (hasCam) std::memset(c.cam + 0x14c, 0, 13);
  }
  void HunterVelocityOverride() override {
    if (hasHunter) c.hunter[0xfa84] = 1;
  }
};

uint32_t count(Rng& r) {
  switch (r.next() % 4) {
    case 0: return 0;
    case 1: return uint32_t(r.next() % 3);
    case 2: return uint32_t(-1 - int(r.next() % 3));
    default: return uint32_t(r.next());
  }
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"state_dodge_oracle"};
  Rng r(1);

  o.exe.patch_jump(0x12e82d0, (const void*)&s_jump_enter);
  o.exe.patch_jump(0x12e8050, (const void*)&s_jump_exit);
  o.exe.patch_jump(0xf329f0, (const void*)&s_fall_mode);
  o.exe.patch_jump(0x12ed3b0, (const void*)&s_jump_vel);
  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x1388420);
  auto o_exit = o.fn<MSABI void (*)(void*, const void*)>(0x13884f0);
  auto o_vf50 = o.fn<MSABI float* (*)(void*, float*)>(0x1388550);

  int n_lock = 0, n_nocam = 0, n_nohunter = 0;
  alignas(16) uint8_t start[kDrv], want[kDrv], mgrStart[0x68], mgrWant[0x68], camStart[0x10], camWant[0x10];
  for (int i = 0; i < n; ++i) {
    for (size_t b = 0; b < kDrv; b++) c.drv[b] = uint8_t(r.next());
    for (auto& b : c.request) b = uint8_t(r.next());
    for (auto& b : c.baseWrites) b = uint8_t(r.next());
    for (auto& b : c.mgr) b = uint8_t(r.next());
    for (size_t b = 0x14c; b < 0x15c; b++) c.cam[b] = uint8_t(r.next());
    c.hunter[0xfa84] = uint8_t(r.next());
    zip::WebZipManager& m = *reinterpret_cast<zip::WebZipManager*>(c.mgr + 0x48);
    m.c48 = count(r), m.c4c = count(r), m.c50 = count(r);
    m.lockout = r.chance(20) ? ext(r) : r.uni(-1, 2);
    const bool hasCam = r.chance(90), hasHunter = r.chance(90);
    put<uint64_t>(c.drv + 0x128, uint64_t(c.cache));
    put<uint64_t>(c.cache + 0x108, hasCam ? uint64_t(c.cam) : 0);
    put<uint64_t>(c.cache + 0x250, uint64_t(c.tracker));
    put<uint64_t>(c.cache + 0x260, uint64_t(c.mgr));
    put<uint64_t>(c.cache + 0x280, hasHunter ? uint64_t(c.hunter.data()) : 0);
    c.next = reinterpret_cast<const void*>(r.next());
    Port port;
    port.hasCam = hasCam, port.hasHunter = hasHunter;

    // OnEnter.
    for (int who = 0; who < 2; ++who) c.log[who].clear();
    std::memcpy(start, c.drv, kDrv);
    std::memcpy(mgrStart, c.mgr, sizeof mgrStart);
    o_enter(c.drv, c.request);
    std::memcpy(want, c.drv, kDrv);
    std::memcpy(mgrWant, c.mgr, sizeof mgrWant);
    std::memcpy(c.drv, start, kDrv);
    std::memcpy(c.mgr, mgrStart, sizeof mgrStart);
    DodgeOnEnter(c.drv[0x362], *reinterpret_cast<DodgeTail*>(c.drv + 0x3a0), c.request, port);
    k.eq_bytes({c.drv, kDrv}, {want, kDrv}, "0x1388420 driver", i);
    k.eq_bytes({c.mgr, sizeof mgrWant}, {mgrWant, sizeof mgrWant}, "0x1388420 zip manager", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1388420 calls", i);
    n_lock += std::memcmp(mgrStart + 0x54, mgrWant + 0x54, 4) != 0;

    // OnExit.
    for (int who = 0; who < 2; ++who) c.log[who].clear();
    std::memcpy(start, c.drv, kDrv);
    std::memcpy(camStart, c.cam + 0x14c, 0x10);
    const uint8_t hunterStart = c.hunter[0xfa84];
    o_exit(c.drv, c.next);
    std::memcpy(want, c.drv, kDrv);
    std::memcpy(camWant, c.cam + 0x14c, 0x10);
    const uint8_t hunterWant = c.hunter[0xfa84];
    std::memcpy(c.drv, start, kDrv);
    std::memcpy(c.cam + 0x14c, camStart, 0x10);
    c.hunter[0xfa84] = hunterStart;
    DodgeOnExit(port);
    k.eq_bytes({c.drv, kDrv}, {want, kDrv}, "0x13884f0 driver", i);
    k.eq_bytes({c.cam + 0x14c, 0x10}, {camWant, 0x10}, "0x13884f0 HeroCameraManager +0x14c", i);
    k.eq_u32(c.hunter[0xfa84], hunterWant, "0x13884f0 hunter +0xfa84", i);
    k.eq_bytes(c.log[0], c.log[1], "0x13884f0 calls", i);

    // vf50, on the driver OnEnter left or with a random velocity.
    if (r.chance(50))
      for (int j = 0; j < 3; ++j) put<float>(c.drv + 0x3c0 + 4 * j, r.chance(10) ? ext(r) : r.uni(-30, 30));
    for (float& v : c.jumpVel) v = r.chance(10) ? ext(r) : r.uni(-60, 60);
    std::memcpy(start, c.drv, kDrv);
    float velWant[3];
    need(o_vf50(c.drv, velWant) == velWant);
    k.eq_bytes({c.drv, kDrv}, {start, kDrv}, "0x1388550 driver", i);
    const Vec3 vel = DodgeVf50({c.jumpVel[0], c.jumpVel[1], c.jumpVel[2]}, *reinterpret_cast<const DodgeTail*>(c.drv + 0x3a0));
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&vel), 12}, {reinterpret_cast<const uint8_t*>(velWant), 12}, "0x1388550 velocity", i);
    n_nocam += !hasCam;
    n_nohunter += !hasHunter;
  }
  std::fprintf(stderr, "0x1388420: %d lockout changes; 0x13884f0: %d without a camera, %d without a hunter\n", n_lock,
               n_nocam, n_nohunter);
  return k.report();
}
