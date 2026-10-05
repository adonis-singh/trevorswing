// Oracle test of HeroStateMeleeAirLocal OnEnter 0x12444a0 (port/state/melee_air.cpp MeleeAirEnterPre / Post) for moves
// without targets: the original from Spider-Man2.exe with the window init 0x1456b20, 0x1465bc0 and its tail 0x1246ca0
// running for real and the move lookup 0xfbe2c0, HeroStateJumpLocal_OnEnter, the CeilingCushioner, the melee manager,
// the event subscriptions, 0x115cb90, the lock-on calls, the processor lookup and State_TimeInPhase patched to logging
// stubs, on random drivers, requests, HeroStateTypes and damage applications. Compares the driver tail (+0x3a0..+0x488)
// and that HeroStateJumpLocal_OnEnter ran between the two halves. Needs the game files.
// Usage: state_melee_air_enter_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_melee_air.h"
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

struct Ctx {
  alignas(16) uint8_t drv[0x500] = {}, cache[0x300] = {}, actor[0x100] = {}, move[0x200] = {}, action[0x300] = {},
                      hst[0x80] = {}, dmg[0x40] = {}, cam[0x100] = {}, proc[0x500] = {};
  alignas(16) Mat4 xf{};
  const void* hstVt[0x20] = {};
  const void* dmgVt[0x20] = {};
  const void* procVt[0x20] = {};
  bool isAir = true, synced = false, hasDmg = true, hasXf = true;
  int jumpEnters = 0;
  uint8_t mid[0x488] = {};
} c;

void need(bool ok) {
  if (!ok) std::abort();
}
template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}

MSABI void* s_move(const void*) { return c.move; }
MSABI bool s_hstIsA(void*, uint32_t h) { return h == 0xa8b625e1 && c.isAir; }
MSABI bool s_dmgIsA(void*, uint32_t h) { return h == 0x65f62a4b && c.synced; }
MSABI void s_jumpEnter(void* drv, void*) {
  need(drv == c.drv);
  c.jumpEnters++;
  std::memcpy(c.mid, c.drv, sizeof c.mid);
}
MSABI void s_nop1(void*) {}
MSABI void s_nop3(void*, uint32_t, uint32_t) {}
MSABI void s_sub(void*, void*) {}
MSABI void s_nop2(void*, uint32_t) {}
MSABI void s_lock(void*, uint64_t, uint64_t, uint64_t) {}
MSABI void* s_proc(void*, int) { return c.proc; }
MSABI uint64_t s_procClass(void*) { return 0x1234; }
MSABI bool s_isA(uint64_t ci, uint64_t want) { return ci == want; }
MSABI void* s_null(void*) { return nullptr; }
MSABI float s_tip(void*, int) { return 0.5f; }

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"state_melee_air_enter_oracle"};
  Rng r(1);
  o.exe.patch_jump(0xfbe2c0, (const void*)&s_move);
  o.exe.patch_jump(0x12e82d0, (const void*)&s_jumpEnter);
  o.exe.patch_jump(0xafa480, (const void*)&s_nop1);
  o.exe.patch_jump(0x10b7bd0, (const void*)&s_nop3);
  o.exe.patch_jump(0x29b9ef0, (const void*)&s_sub);
  o.exe.patch_jump(0x115cb90, (const void*)&s_nop2);
  o.exe.patch_jump(0xf69850, (const void*)&s_lock);
  o.exe.patch_jump(0x36743a0, (const void*)&s_proc);
  o.exe.patch_jump(0x29ba530, (const void*)&s_isA);
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_null);
  o.exe.patch_jump(0x28a8970, (const void*)&s_null);
  o.exe.patch_jump(0x3673d20, (const void*)&s_tip);
  c.hstVt[0x40 / 8] = (const void*)&s_hstIsA;
  c.dmgVt[0x40 / 8] = (const void*)&s_dmgIsA;
  c.procVt[0x48 / 8] = (const void*)&s_procClass;
  put<uint64_t>(c.hst, uint64_t(c.hstVt));
  put<uint64_t>(c.dmg, uint64_t(c.dmgVt));
  put<uint64_t>(c.proc, uint64_t(c.procVt));
  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x12444a0);

  int nKeep = 0, nSynced = 0, nDir = 0;
  alignas(16) uint8_t start[0x488], want[0x488];
  for (int i = 0; i < n; ++i) {
    for (size_t b = 0x18; b < 0x488; b++) c.drv[b] = uint8_t(r.next());
    put<uint64_t>(c.drv + 0x10, uint64_t(c.actor));
    put<uint64_t>(c.drv + 0x128, uint64_t(c.cache));
    put<uint64_t>(c.cache + 0x108, uint64_t(c.cam));
    put<uint64_t>(c.cache + 0x178, uint64_t(c.cam));
    put<uint64_t>(c.cache + 0xd8, uint64_t(c.cam));
    put<uint64_t>(c.cache + 0x118, uint64_t(c.cam));
    c.hasXf = r.chance(95);
    put<uint64_t>(c.actor, c.hasXf ? uint64_t(&c.xf) : 0);
    for (int q = 0; q < 4; q++) c.xf.r[q] = {r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1), 0};
    // the move: no targets; its HeroStateType and damage application
    put<int32_t>(c.move + 0x68, 0);
    c.move[0x1b8] = uint8_t(r.next());
    put<uint64_t>(c.move + 0x90, uint64_t(c.action));
    put<uint64_t>(c.action + 0x258, uint64_t(c.hst));
    c.hasDmg = true;  // 0x12444a0 calls the object's IsA before its null test: MSM2 moves always have one
    put<uint64_t>(c.move + 0x138 + 0x28, c.hasDmg ? uint64_t(c.dmg) : 0);
    put<uint64_t>(c.action + 0x268 + 0x28, c.hasDmg ? uint64_t(c.dmg) : 0);
    c.isAir = r.chance(90);
    c.synced = r.chance(50);
    MeleeAirStateType hst{};
    hst.keepMomentum = r.chance(60);
    hst.isJumpToAir = 0;  // +0x31: the lock-on notification needs a target
    hst.f41 = uint8_t(r.chance(30));
    std::memcpy(c.hst + 0x28, reinterpret_cast<const uint8_t*>(&hst) + 0x28, 0x70 - 0x28);
    // the request
    MeleeAirData d;
    for (size_t b = 0; b < sizeof d; b++) reinterpret_cast<uint8_t*>(&d)[b] = uint8_t(r.next());
    d.dir = r.chance(30) ? Vec3{0, 0, 0} : r.chance(5) ? Vec3{NAN, 0, 0} : Vec3{r.uni(-1, 1), 0, r.uni(-1, 1)};
    d.fb6 = r.chance(70) ? 0 : 1;

    std::memcpy(start, c.drv, sizeof start);
    c.jumpEnters = 0;
    o_enter(c.drv, &d);
    need(c.jumpEnters == 1);
    std::memcpy(want, c.drv, sizeof want);
    const uint8_t* mid = c.mid;
    // the port: the first half against the original's driver at its HeroStateJumpLocal_OnEnter, the second after it
    std::memcpy(c.drv, start, sizeof start);
    MeleeAirTail& t = *reinterpret_cast<MeleeAirTail*>(c.drv + 0x3a0);
    const Vec3 row2 = c.hasXf ? Vec3{c.xf.r[2].x, c.xf.r[2].y, c.xf.r[2].z} : o.exe.ref<Vec3>(0xa019980 + 0x20);
    MeleeAirEnterPre(t, d, c.isAir ? &hst : nullptr, row2);
    k.eq_bytes({c.drv + 0x3a0, 0xe8}, {mid + 0x3a0, 0xe8}, "0x12444a0 before HeroStateJumpLocal_OnEnter", i);
    std::memcpy(c.drv, mid, sizeof c.mid);
    MeleeAirEnterPost(t, c.hasDmg && c.synced, d);
    k.eq_bytes({c.drv + 0x3a0, 0xe8}, {want + 0x3a0, 0xe8}, "0x12444a0 tail", i);
    nKeep += (t.flags & 0x10) != 0;
    nSynced += (t.flags & 4) != 0;
    nDir += d.dir.x == 0.0f && d.dir.z == 0.0f;
  }
  std::fprintf(stderr, "0x12444a0: %d keeping momentum, %d synced damage, %d zero directions\n", nKeep, nSynced, nDir);
  return k.report();
}
