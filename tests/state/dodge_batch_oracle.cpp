// The HeroStateAirDodgeLocal / HeroStateJumpDodgeLocal batch bodies (msm2/state_dodge_batch.h) against the exe: the
// +0x10 batches 0x12c0000 (one instance) and 0x12e3d70 on the targeting probe config, the +0x00 batch 0x12bfe10 (one
// instance) and 0x12e3ab0 on the driver and their ordered calls.
#include <bit>
#include <cstdio>
#include <cstring>
#include <vector>

#include "msm2/state_dodge_batch.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;
#define MSABI __attribute__((ms_abi))

namespace {
uint64_t rng = 0x5eed0dd9e0b47c11;
uint64_t next() {
  uint64_t z = (rng += 0x9e3779b97f4a7c15ull);
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
  return z ^ (z >> 31);
}
bool chance(int pct) { return int(next() % 100) < pct; }
float value(float range) {
  const uint32_t special[] = {0, 0x80000000, 0x7fc01234, 0x7f800000, 0xff800000, 0x38d1b717, 0xb8d1b717};
  if (chance(4)) return std::bit_cast<float>(special[next() % std::size(special)]);
  return (float(int64_t(next() % 200001) - 100000) / 100000.0f) * range;
}
template <class T> void put(uint8_t* p, size_t off, const T& v) { std::memcpy(p + off, &v, sizeof v); }
template <class T> T get(const uint8_t* p, size_t off) { T v; std::memcpy(&v, p + off, sizeof v); return v; }

alignas(16) uint8_t drv[0x400];
alignas(16) uint8_t cache[0x400];
std::vector<uint8_t> targeting(0x15100);
alignas(16) uint8_t config[0x1200];
alignas(16) uint8_t traversal[0x900];
alignas(16) uint8_t lockObj[0x800];
alignas(16) uint8_t actor[0x90];
alignas(16) uint8_t entity[0x90];
alignas(16) uint8_t wam[0x120];
alignas(16) uint8_t tmObj[0x100];
uint8_t graph, c178, c80, c1a8, buttons, c100;
alignas(16) uint8_t entryRec[0x100];

struct Case {
  float duration, time[2], timeInState, delay, actorValue, lock7e0;
  bool entityLive, hasWam;
} k;
std::vector<uint32_t> calls[2];
int side;
void add(std::initializer_list<uint32_t> w) { calls[side].insert(calls[side].end(), w); }
uint32_t fb(float f) { return std::bit_cast<uint32_t>(f); }
int timeCalls;

// ---- exe-side stubs
MSABI void* n_config(void* m) { if (m != &c178 + 1) {} return config; }
MSABI float n_duration(void* g, uint64_t l) { if (g != &graph || l) std::abort(); add({1}); return k.duration; }
MSABI float n_time(void* g, uint64_t l) { if (g != &graph || l) std::abort(); add({2}); return k.time[timeCalls++ & 1]; }
MSABI float n_inState(void* d) { if (d != drv) std::abort(); add({3}); return k.timeInState; }
MSABI void n_motion(void* d, float dt) { if (d != drv) std::abort(); add({4, fb(dt)}); }
MSABI void n_exit178(void* c) { if (c != &c178) std::abort(); add({5}); }
MSABI void* n_cfg80(void* c) { if (c != &c80) std::abort(); add({6}); put(traversal, 0x810, k.delay); return traversal; }
MSABI void n_start178(void* c, uint32_t mode, float t) { if (c != &c178) std::abort(); add({7, mode, fb(t)}); }
MSABI void* n_lock(void* c) { if (c != &c178) std::abort(); add({8}); put(lockObj, 0x7e0, k.lock7e0); return lockObj; }
MSABI float n_actorValue(void* a, uint32_t h, uint64_t z) { if (a != actor || z) std::abort(); add({9, h}); return k.actorValue; }
MSABI void* n_entity(const uint32_t* h) { add({10, *h}); return k.entityLive ? entity : nullptr; }
MSABI void* n_find(void* list, const void* info) {
  if ((list != entity + 0x58 && list != entity + 0x80) || info != ts::Oracle::get().exe.at(0xb2173d0)) std::abort();
  return k.hasWam ? wam : nullptr;
}
MSABI void n_1a8(void* c, uint32_t f) { if (c != &c1a8 || f != 0x20000) std::abort(); add({11}); }
MSABI void n_consume(void* b, uint32_t id, float w, uint64_t a, uint64_t d) { if (b != &buttons) std::abort(); add({12, id, fb(w), uint32_t(a), uint32_t(d & 0xff)}); }
MSABI void n_minTime(void* t, float v) { if (t != tmObj) std::abort(); add({13, fb(v)}); }
MSABI void* n_platform(void* c, Vec3* out, const void*, const Vec3* v) { if (c != &c100) std::abort(); *out = *v; return out; }
MSABI void* n_actorPos(void*) { return actor; }

// ---- port side
struct AirCalls final : AirDodgeBatchCalls {
  float dt;
  void Cache178Exit() override { add({5}); }
  float TargetDelay() override { add({6}); return k.delay; }
  float TimeInState() override { add({3}); return k.timeInState; }
  void Cache178Start() override { add({7, 4, fb(-1.0f)}); }
  void Motion() override { add({4, fb(dt)}); }
};
struct JumpCalls final : JumpDodgeBatchCalls {
  float dt;
  int t = 0;
  void Motion() override { add({4, fb(dt)}); }
  uint64_t Cache178Lock() override { add({8}); return 1; }
  float ActorValue(uint32_t h) override { add({9, h}); return k.actorValue; }
  float Lock7e0(uint64_t) override { return k.lock7e0; }
  void Cache178Set(float v) override { add({7, 3, fb(v)}); }
  float AnimTime() override { add({2}); return k.time[t++ & 1]; }
  uint64_t Entity(uint32_t h) override { add({10, h}); return k.entityLive ? 1 : 0; }
  void TargetFlag(uint64_t, bool on) override {
    if (!k.hasWam) return;
    uint32_t f = get<uint32_t>(wam, 0x108);
    put(wam, 0x108, on ? f | 0x100u : f & ~0x100u);
  }
  void Cache1a8Clear() override { add({11}); }
  float TimeInState() override { add({3}); return k.timeInState; }
  void Consume(uint32_t b) override { add({12, b, 0, 0, 0}); }
  void TmMinTime(float v) override { add({13, fb(v)}); }
};

DodgeToWallRange range(size_t off) {
  DodgeToWallRange r;
  std::memcpy(&r, config + off, sizeof r);
  return r;
}
}  // namespace

int main() {
  ts::set_game_mxcsr();
  auto& o = ts::Oracle::get();
  o.exe.patch_jump(0x1086c10, reinterpret_cast<const void*>(n_config));
  o.exe.patch_jump(0x28cc330, reinterpret_cast<const void*>(n_duration));
  o.exe.patch_jump(0x28cc750, reinterpret_cast<const void*>(n_time));
  o.exe.patch_jump(0x3673d70, reinterpret_cast<const void*>(n_inState));
  o.exe.patch_jump(0x12f0380, reinterpret_cast<const void*>(n_motion));
  o.exe.patch_jump(0x10b6c30, reinterpret_cast<const void*>(n_exit178));
  o.exe.patch_jump(0x107ddc0, reinterpret_cast<const void*>(n_cfg80));
  o.exe.patch_jump(0x10b9400, reinterpret_cast<const void*>(n_start178));
  o.exe.patch_jump(0x10b7370, reinterpret_cast<const void*>(n_lock));
  o.exe.patch_jump(0x3256ed0, reinterpret_cast<const void*>(n_actorValue));
  o.exe.patch_jump(0x28a8970, reinterpret_cast<const void*>(n_entity));
  o.exe.patch_jump(0x29bd860, reinterpret_cast<const void*>(n_find));
  o.exe.patch_jump(0x29bea20, reinterpret_cast<const void*>(n_find));
  o.exe.patch_jump(0xf26ea0, reinterpret_cast<const void*>(n_1a8));
  o.exe.patch_jump(0x1056b90, reinterpret_cast<const void*>(n_consume));
  o.exe.patch_jump(0x113a470, reinterpret_cast<const void*>(n_minTime));
  o.exe.patch_jump(0x3533ae0, reinterpret_cast<const void*>(n_platform));
  o.exe.patch_jump(0x29ba760, reinterpret_cast<const void*>(n_actorPos));
  put(drv, 0x128, static_cast<void*>(cache));
  put(drv, 0x10, static_cast<void*>(actor));
  put(drv, 0x110, static_cast<void*>(tmObj));
  put(cache, 0x258, static_cast<void*>(targeting.data()));
  put(cache, 0x50, static_cast<void*>(&graph));
  put(cache, 0x168, static_cast<void*>(&c178 + 1));
  put(cache, 0x178, static_cast<void*>(&c178));
  put(cache, 0x80, static_cast<void*>(&c80));
  put(cache, 0x1a8, static_cast<void*>(&c1a8));
  put(cache, 0x68, static_cast<void*>(&buttons));
  put(cache, 0x100, static_cast<void*>(&c100));
  uint64_t checks = 0, fails = 0, probes[2] = {}, apexOn = 0, consumes = 0;
  using Batch = void (MSABI *)(void**, uint32_t, float);
  using Body = void (MSABI *)(void*, float);
  for (uint32_t test = 0; test < 400000; ++test) {
    const int fn = int(next() % 4);  // 0 AirDodge +0x10, 1 JumpDodge +0x10, 2 AirDodge +0x00, 3 JumpDodge +0x00
    for (size_t i = 0; i < sizeof drv; i += 8) put(drv, i, next());
    put(drv, 0x128, static_cast<void*>(cache));
    put(drv, 0x10, static_cast<void*>(actor));
    put(drv, 0x110, static_cast<void*>(tmObj));
    drv[0x25] = 1;
    put(drv, 0x18, 1.0f);
    put(drv, 0x270, chance(50) ? value(2.0f) : 0.0f);
    put(drv, 0x268, value(2.0f));
    put(drv, 0x24c, chance(5) ? 0.0f : value(40.0f));
    put(drv, 0x25c, value(20.0f));
    for (int i = 0; i < 3; ++i) put(drv, 0x1b0 + 4 * i, value(30.0f));
    drv[0x363] = chance(50);
    drv[0x360] = chance(70);
    drv[0x3d0] = uint8_t(next());
    drv[0x3d1] = chance(50);
    put(drv, 0x3a0, chance(50) ? uint32_t(next()) : 0u);    // AirDodge target / JumpDodge animEnd below
    put(drv, 0x3a0 + (fn == 3 ? 0 : 0x100), value(2.0f));
    put(drv, 0x3c4, chance(50) ? uint32_t(next()) : 0u);    // JumpDodge target
    put(drv, 0x3c8, value(2.0f));
    put(drv, 0x3cc, value(2.0f));
    drv[0x3dd] = chance(50), drv[0x3de] = chance(50), drv[0x3c1] = chance(50), drv[0x3c2] = chance(50);
    for (auto& b : entryRec) b = uint8_t(next());
    entryRec[0xdd] = chance(50);
    put(drv, 0x3b8, static_cast<void*>(entryRec));
    for (size_t i = 0x1100; i < 0x1138; i += 4) put(config, i, value(10.0f));
    k.duration = value(3.0f);
    k.time[0] = value(3.0f);
    k.time[1] = chance(50) ? k.time[0] : value(3.0f);
    if (chance(10)) k.time[0] = k.time[1] = 0.0f;
    k.timeInState = chance(10) ? 0.25f : value(1.0f);
    k.delay = value(1.0f);
    k.actorValue = value(1.0f);
    k.lock7e0 = value(1.0f);
    k.entityLive = chance(50);
    k.hasWam = chance(50);
    put(wam, 0x108, uint32_t(next()));
    const float dt = value(0.05f);
    for (int s = 0; s < 2; ++s) calls[s].clear();
    alignas(16) uint8_t start[0x400], wamStart[0x120];
    std::memcpy(start, drv, sizeof start);
    std::memcpy(wamStart, wam, sizeof wam);
    std::memset(targeting.data() + 0x14ec0, 0xcd, 0x28);
    targeting[0x1503e] = 0;
    // port
    side = 0;
    timeCalls = 0;
    alignas(16) uint8_t port[0x400];
    std::memcpy(port, drv, sizeof port);
    uint8_t portTarget[0x28];
    std::memset(portTarget, 0xcd, sizeof portTarget);
    auto& pd = *reinterpret_cast<AirMotionDriver*>(port);
    if (fn <= 1) {
      add({2});
      float end = get<float>(port, 0x270);
      if (!(end > 0.0f)) { add({1}); end = k.duration; }
      add({2});
      const float pr = DodgeWallProgress(end, k.time[0]);
      const DodgeWallConfig cfg = fn == 0 ? AirDodgeWallProbe(pr, range(0x1100))
                                          : JumpDodgeWallProbe(pr, get<Vec3>(port, 0x1b0), get<float>(port, 0x25c), range(0x1120));
      std::memcpy(portTarget, &cfg, 0x24);
      portTarget[0x24] = 0;
      calls[0].clear();  // the order of the anim reads is fixed by the code above; compare the result only
    } else if (fn == 2) {
      AirCalls c;
      c.dt = dt;
      AirDodgeBatchA(pd, *reinterpret_cast<AirDodgeTail*>(port + 0x3a0), c);
    } else {
      JumpCalls c;
      c.dt = dt;
      JumpDodgeBatchA(pd, port[0x360], port[0x36a], get<float>(port, 0x268), *reinterpret_cast<JumpDodgeTail*>(port + 0x3a0), c);
    }
    alignas(16) uint8_t wamPort[0x120];
    std::memcpy(wamPort, wam, sizeof wam);
    // exe
    std::memcpy(wam, wamStart, sizeof wam);
    side = 1;
    timeCalls = 0;
    void* list[1] = {drv};
    if (fn == 0) o.fn<Batch>(0x12c0000)(list, 1, dt);
    else if (fn == 1) o.fn<Body>(0x12e3d70)(drv, dt);
    else if (fn == 2) o.fn<Batch>(0x12bfe10)(list, 1, dt);
    else o.fn<Body>(0x12e3ab0)(drv, dt);
    if (fn <= 1) {
      calls[1].clear();
      ++probes[fn];
      checks += 3;
      if (std::memcmp(portTarget, targeting.data() + 0x14ec0, 0x25) != 0 && fails++ < 8) {
        std::printf("FAIL probe fn%d case%u\n", fn, test);
        for (int i = 0; i < 0x25; i += 4) std::printf("  +%02x port %08x exe %08x\n", i, get<uint32_t>(portTarget, i), get<uint32_t>(targeting.data() + 0x14ec0, i));
      }
      if (targeting[0x1503e] != 1 && fails++ < 8) std::printf("FAIL arm fn%d case%u\n", fn, test);
      if (std::memcmp(drv, start, sizeof start) != 0 && fails++ < 8) std::printf("FAIL driver written fn%d case%u\n", fn, test);
      continue;
    }
    checks += 3;
    if (std::memcmp(port, drv, sizeof port) != 0 && fails++ < 8) {
      std::printf("FAIL driver fn%d case%u\n", fn, test);
      for (size_t i = 0; i < sizeof port; ++i) if (port[i] != drv[i]) { std::printf("  first +%zx\n", i); break; }
    }
    if (calls[0] != calls[1] && fails++ < 8) {
      std::printf("FAIL calls fn%d case%u\n", fn, test);
      for (int s = 0; s < 2; ++s) { for (uint32_t w : calls[s]) std::printf(" %x", w); std::printf("\n"); }
    }
    if (std::memcmp(wamPort, wam, sizeof wam) != 0 && fails++ < 8) std::printf("FAIL wam fn%d case%u\n", fn, test);
    if (fn == 3 && drv[0x3dd]) ++apexOn;
    for (size_t i = 0; i + 1 < calls[1].size(); ++i) if (calls[1][i] == 12) ++consumes;
  }
  std::printf("dodge_batch_oracle: %llu checks, %llu mismatches; probes air %llu jump %llu, apex windows %llu, consumes %llu\n",
              (unsigned long long)checks, (unsigned long long)fails, (unsigned long long)probes[0],
              (unsigned long long)probes[1], (unsigned long long)apexOn, (unsigned long long)consumes);
  return fails ? 1 : 0;
}
