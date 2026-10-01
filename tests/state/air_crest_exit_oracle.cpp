// Oracle test of HeroStateJumpOverLedgeLocal CheckTransitions 0x12f3970 and OnExit 0x12f39d0, shared by
// HeroStateWallRunTopCrestLocal (port/state/air_crest.cpp OverLedgeCheckTransitions, OverLedgeOnExit): the
// originals from Spider-Man2.exe with the HeroTransitionManager pickup vf+0x758, JumpLocal_CheckTransitions 0x12e8950,
// JumpLocal_OnExit 0x12e8050, 0x29ba730 and the event send 0x2a3eea0 patched to logging stubs, against the port with
// the calls logging the same way, on random drivers. Compares results, the driver (0x4f8 bytes), HeroCameraManager
// +0x14c..+0x158, the sent event and the call logs. Needs the game files.
// Usage: state_air_crest_exit_oracle <recordings> <test set> [cases]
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

enum Call : uint32_t { kPickup, kJumpChecks, kJumpExit, kHandle, kEvent };

struct Ctx {
  std::vector<uint8_t> log[2];
  const void* tmVtable[0x100] = {};
  alignas(16) uint8_t drv[0x500] = {}, cache[0x200] = {}, cam[0x200] = {}, tm[0x10] = {};
  alignas(16) uint8_t event[2][0x140] = {};
  const void* next = nullptr;
  const void* evClass = nullptr;
  uint32_t handle = 0;
  bool pickup = false, jump = false;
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
MSABI bool s_pickup(void* tm, uint64_t arg) {
  need(tm == c.tm);
  call(1, kPickup), val(1, uint8_t(arg));
  return c.pickup;
}
MSABI bool s_jump_checks(void* drv) {
  need(drv == c.drv);
  call(1, kJumpChecks);
  return c.jump;
}
MSABI void s_jump_exit(void* drv, const void* next) {
  need(drv == c.drv && next == c.next);
  call(1, kJumpExit);
}
MSABI const uint32_t* s_handle(void* drv, uint32_t* tmp) {
  need(drv == c.drv);
  *tmp = c.handle;
  return tmp;
}
MSABI uint8_t* s_event(const void* cls, uint64_t hash, uint64_t handle, uint64_t a4, uint64_t a5, uint64_t a6,
                       uint64_t a7, uint64_t a8, uint64_t a9, float a10, float a11, uint64_t a12, uint64_t a13) {
  need(cls == c.evClass);
  call(1, kEvent), val(1, uint32_t(hash)), val(1, uint32_t(handle)), val(1, a4), val(1, uint32_t(a5)),
      val(1, uint8_t(a6)), val(1, a7), val(1, uint32_t(a8)), val(1, uint8_t(a9)), val(1, a10), val(1, a11),
      val(1, a12), val(1, a13);
  return c.event[1];
}

struct Port final : OverLedgeCheckCalls, OverLedgeExitCalls {
  uint8_t cam[13];
  bool hasCam = false;
  bool Pickup() override {
    call(0, kPickup), val(0, uint8_t(1));
    return c.pickup;
  }
  bool JumpChecks() override {
    call(0, kJumpChecks);
    return c.jump;
  }
  void JumpOnExit() override { call(0, kJumpExit); }
  void LedgeEvent(uint32_t kind) override {
    call(0, kEvent), val(0, 0x42fcd843u), val(0, c.handle), val(0, uint64_t(0)), val(0, 0u), val(0, uint8_t(0)),
        val(0, uint64_t(0)), val(0, 0u), val(0, uint8_t(1)), val(0, 0.0f), val(0, 0.0f), val(0, uint64_t(0)),
        val(0, uint64_t(0));
    put(c.event[0] + 0x138, kind);
    put(c.event[0] + 0x08, *reinterpret_cast<uint64_t*>(c.event[0] + 0x08) | 0x200);
    put(c.event[0] + 0x18, *reinterpret_cast<uint64_t*>(c.event[0] + 0x18) | 0x200);
  }
  void CameraHintClear() override {
    if (hasCam) std::memset(cam, 0, sizeof cam);
  }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"state_air_crest_exit_oracle"};
  Rng r(1);

  o.exe.patch_jump(0x12e8950, (const void*)&s_jump_checks);
  o.exe.patch_jump(0x12e8050, (const void*)&s_jump_exit);
  o.exe.patch_jump(0x29ba730, (const void*)&s_handle);
  o.exe.patch_jump(0x2a3eea0, (const void*)&s_event);
  c.evClass = &o.exe.ref<uint8_t>(0xbb51c20);
  c.tmVtable[0x758 / 8] = (const void*)&s_pickup;
  put<uint64_t>(c.tm, uint64_t(c.tmVtable));
  auto o_check = o.fn<MSABI bool (*)(void*)>(0x12f3970);
  auto o_exit = o.fn<MSABI void (*)(void*, const void*)>(0x12f39d0);

  int n_pick = 0, n_gate = 0, n_checks = 0, n_hint = 0, n_nocam = 0;
  alignas(16) uint8_t start[0x4f8], want[0x4f8], camStart[16], camWant[16], evStart[0x140];
  for (int i = 0; i < n; ++i) {
    for (size_t b = 0; b < 0x4f8; b++) c.drv[b] = uint8_t(r.next());
    put<uint64_t>(c.drv + 0x110, uint64_t(c.tm));
    put<uint64_t>(c.drv + 0x128, uint64_t(c.cache));
    const bool hasCam = r.chance(90);
    put<uint64_t>(c.cache + 0x108, hasCam ? uint64_t(c.cam) : 0);
    for (size_t b = 0x14c; b < 0x15c; b++) c.cam[b] = uint8_t(r.next());
    AirMotionDriver& d = *reinterpret_cast<AirMotionDriver*>(c.drv);
    OverLedgeTail& t = *reinterpret_cast<OverLedgeTail*>(c.drv + 0x3a0);
    d.vy = r.chance(10) ? ext(r) : r.uni(-20, 20);
    t.above = uint8_t(r.chance(50) ? 0 : r.next());
    t.camHint = uint8_t(r.chance(50) ? 0 : r.next());
    c.pickup = r.chance(20);
    c.jump = r.chance(50);
    c.handle = uint32_t(r.next());
    c.next = reinterpret_cast<const void*>(r.next());
    for (size_t b = 0; b < sizeof evStart; b++) evStart[b] = uint8_t(r.next());

    // CheckTransitions.
    for (int who = 0; who < 2; ++who) c.log[who].clear();
    std::memcpy(start, c.drv, sizeof start);
    const bool wantCheck = o_check(c.drv);
    Port port;
    const bool gotCheck = OverLedgeCheckTransitions(d.vy, t, port);
    k.eq_u32(gotCheck, wantCheck, "0x12f3970 result", i);
    k.eq_bytes({c.drv, 0x4f8}, {start, 0x4f8}, "0x12f3970 driver", i);
    k.eq_bytes(c.log[0], c.log[1], "0x12f3970 calls", i);

    // OnExit.
    for (int who = 0; who < 2; ++who) c.log[who].clear(), std::memcpy(c.event[who], evStart, sizeof evStart);
    std::memcpy(camStart, c.cam + 0x14c, 16);
    o_exit(c.drv, c.next);
    std::memcpy(want, c.drv, sizeof want);
    std::memcpy(camWant, c.cam + 0x14c, 16);
    std::memcpy(c.drv, start, sizeof start);
    std::memcpy(c.cam + 0x14c, camStart, 16);
    port.hasCam = hasCam;
    std::memcpy(port.cam, camStart, 13);
    OverLedgeOnExit(t, port);
    std::memcpy(c.cam + 0x14c, port.cam, 13);
    k.eq_bytes({c.drv, 0x4f8}, {want, 0x4f8}, "0x12f39d0 driver", i);
    k.eq_bytes({c.cam + 0x14c, 16}, {camWant, 16}, "0x12f39d0 HeroCameraManager +0x14c", i);
    k.eq_bytes({c.event[0], 0x140}, {c.event[1], 0x140}, "0x12f39d0 event", i);
    k.eq_bytes(c.log[0], c.log[1], "0x12f39d0 calls", i);

    const OverLedgeTail& t0 = *reinterpret_cast<const OverLedgeTail*>(start + 0x3a0);
    const float vy = reinterpret_cast<const AirMotionDriver*>(start)->vy;
    if (c.pickup) n_pick++;
    else if (!t0.above && !(0.0f >= vy)) n_gate++;
    else n_checks++;
    n_hint += t0.camHint != 0;
    n_nocam += t0.camHint != 0 && !hasCam;
  }
  std::fprintf(stderr, "0x12f3970: %d pickups, %d rising below the top, %d jump checks; 0x12f39d0: %d camera hints "
               "cleared (%d without a camera)\n", n_pick, n_gate, n_checks, n_hint, n_nocam);
  return k.report();
}
