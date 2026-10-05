// Oracle test of HeroStateJumpLandLocal's motion prologue (port/state/jump_land.cpp JumpLandMotionPrologue): the
// original 0x12e6ee0 with 0x12e6c60 running for real and Handle_Get, the instance lookup, EntityConfig_Range, the event
// subscription 0x29b9ef0, the component lookups, the ability lock's vf14, 0x11389d0 and Run's motion 0x1308910 patched
// to logging stubs, on random drivers, clips and ranges. Compares the driver (0x378 bytes) and the call logs.
// Needs the game files. Usage: state_jump_land_motion_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>

#include "msm2/state_jump_land.h"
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
float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, -0.0001f, 1.0f, -1.0f, 1e30f, INFINITY, NAN};
  return k[r.next() % 8];
}
float pick(Rng& r, float lo, float hi) { return r.chance(6) ? ext(r) : r.uni(lo, hi); }

enum Call : uint32_t { kRange = 1, kSubscribe, kQuick, kLock, kJump, kRun };

struct Ctx {
  std::vector<uint8_t> log[2];
  uint64_t base = 0;
  alignas(16) uint8_t drv[0x400] = {}, cache[0x300] = {}, graph[0x100] = {}, actor[0x100] = {}, inst[0x500] = {},
                      lock[0x10] = {}, quick[0x10] = {};
  alignas(16) Mat4 xf{};
  const void* lockVt[0x20] = {};
  std::map<uint32_t, float> ranges;
  bool hasClip = true, hasQuick = true, hasLock = true, locked = false, jump = false;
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

MSABI uint32_t* s_handle(void*, uint32_t* out, uint32_t) {
  *out = 9;
  return out;
}
MSABI void* s_lookup(void*, uint32_t) { return c.hasClip ? c.inst : nullptr; }
MSABI float s_range(void* actor, void* inst, uint32_t key) {
  need(actor == c.actor && inst == c.inst);
  call(1, kRange), val(1, key);
  return c.ranges.at(key);
}
MSABI void s_subscribe(void* drv, const uint64_t* desc) {
  need(drv == c.drv);
  call(1, kSubscribe), val(1, desc[0] - c.base);
}
MSABI void* s_findcomp(void* list, void* cls) {
  need(list == c.actor + 0x58 && reinterpret_cast<uint64_t>(cls) - c.base == 0xb6b4db0);
  call(1, kQuick);
  return c.hasQuick ? c.quick : nullptr;
}
MSABI void* s_findcomp2(void*, void*) { std::abort(); }
MSABI bool s_lock(void* l, uint32_t id) {
  need(l == c.lock && id == 6);
  call(1, kLock);
  return c.locked;
}
MSABI bool s_jump(void*, uint8_t a, float w) {
  need(a == 1);
  call(1, kJump), val(1, w);
  return c.jump;
}
MSABI void s_run(void* drv, float) {
  need(drv == c.drv);
  call(1, kRun);
}

struct Port final : JumpLandMotionEnv {
  bool Clip(float* time) override {
    if (!c.hasClip) return false;
    float d, p;
    std::memcpy(&d, c.inst + 0x400, 4);
    std::memcpy(&p, c.inst + 0x3f4, 4);
    *time = d * p;
    return true;
  }
  float ClipRange(uint32_t key) override {
    call(0, kRange), val(0, key);
    return c.ranges.at(key);
  }
  Vec3 ActorForward() override { return {c.xf.r[2].x, c.xf.r[2].y, c.xf.r[2].z}; }
  void SubscribeStopTurn() override { call(0, kSubscribe), val(0, uint64_t(0x12e6e50)); }
  bool QuickRecovery() override {
    call(0, kQuick);
    return c.hasQuick;
  }
  bool LockedSix() override {
    if (!c.hasLock) return false;
    call(0, kLock);
    return c.locked;
  }
  bool JumpPressed(float w) override {
    call(0, kJump), val(0, w);
    return c.jump;
  }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"state_jump_land_motion_oracle"};
  Rng r(1);
  c.base = o.exe.base;
  o.exe.patch_jump(0x28d2480, (const void*)&s_handle);
  o.exe.patch_jump(0x28b6720, (const void*)&s_lookup);
  o.exe.patch_jump(0x3257000, (const void*)&s_range);
  o.exe.patch_jump(0x29b9ef0, (const void*)&s_subscribe);
  o.exe.patch_jump(0x29bea20, (const void*)&s_findcomp);
  o.exe.patch_jump(0x29bd860, (const void*)&s_findcomp2);
  o.exe.patch_jump(0x11389d0, (const void*)&s_jump);
  o.exe.patch_jump(0x1308910, (const void*)&s_run);
  c.lockVt[0x70 / 8] = (const void*)&s_lock;
  put<uint64_t>(c.lock, uint64_t(c.lockVt));
  auto o_motion = o.fn<MSABI void (*)(void*, float, float)>(0x12e6ee0);

  int nRead = 0, nStop = 0, nEvents = 0, nJump = 0;
  alignas(16) uint8_t start[0x378], mine[0x378];
  for (int i = 0; i < n; ++i) {
    for (size_t b = 0x18; b < 0x378; b++) c.drv[b] = uint8_t(r.next());
    put<uint64_t>(c.drv + 0x10, uint64_t(c.actor));
    put<uint64_t>(c.drv + 0x110, uint64_t(c.cache));  // the TM (only passed to the 0x11389d0 stub)
    put<uint64_t>(c.drv + 0x128, uint64_t(c.cache));
    JumpLandDriver& d = *reinterpret_cast<JumpLandDriver*>(c.drv);
    d.clipRead = r.chance(70) ? 0 : 1;
    d.events = r.chance(50) ? 0 : 1;
    d.eventJump = r.chance(70) ? 0 : 1;
    d.f373 = r.chance(70) ? 0 : 1;
    put<uint64_t>(c.cache + 0x50, uint64_t(c.graph));
    c.hasLock = r.chance(70);
    put<uint64_t>(c.cache + 0x60, c.hasLock ? uint64_t(c.lock) : 0);
    put<uint64_t>(c.actor, uint64_t(&c.xf));
    put<uint16_t>(c.actor + 0x88, 0);
    c.xf.r[2] = {r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1), 0};
    put<float>(c.inst + 0x400, pick(r, 0, 3));
    put<float>(c.inst + 0x3f4, pick(r, 0, 1));
    c.hasClip = r.chance(90);
    c.hasQuick = r.chance(60);
    c.locked = r.chance(30);
    c.jump = r.chance(50);
    c.ranges.clear();
    for (uint32_t key : {0x36671470u, 0x2d62526cu, 0xdaec0b0du}) c.ranges[key] = r.chance(30) ? -1.0f : pick(r, 0, 2);

    std::memcpy(start, c.drv, sizeof start);
    for (int who = 0; who < 2; ++who) c.log[who].clear();
    o_motion(c.drv, 0.0f, 1.0f / 60);
    std::memcpy(mine, c.drv, sizeof mine);
    std::memcpy(c.drv, start, sizeof start);
    Port port;
    JumpLandMotionPrologue(d, port);
    call(0, kRun);
    k.eq_bytes({c.drv, 0x378}, {mine, 0x378}, "0x12e6ee0 driver", i);
    k.eq_bytes(c.log[0], c.log[1], "0x12e6ee0 calls", i);
    const JumpLandDriver& w = *reinterpret_cast<const JumpLandDriver*>(mine);
    nRead += !reinterpret_cast<const JumpLandDriver*>(start)->clipRead && c.hasClip;
    nStop += (w.run.f34c & 0x10) != 0;
    nEvents += w.events;
    nJump += w.f373;
  }
  std::fprintf(stderr, "0x12e6ee0: %d clip reads, %d stop turns, %d with events, %d handspring jumps\n", nRead, nStop,
               nEvents, nJump);
  return k.report();
}
