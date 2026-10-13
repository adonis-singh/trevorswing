// Oracle test of HeroStateMeleeAirLocal OnEnter 0x12444a0 (port/state/melee_air.cpp MeleeAirEnterPre / Post) for moves with no,
// one or two targets: the original from Spider-Man2.exe with the window init 0x1456b20 and 0x1465bc0 running for
// real and its tail jump 0x1246ca0 (the facing toward the target, forced), the move lookup 0xfbe2c0, the target's resolve 0x28a8970 and location 0x2afae80 / 0x2afa600, HeroStateJumpLocal_OnEnter, the
// CeilingCushioner, the melee manager, the event subscriptions, 0x115cb90, the combat camera's 0x103b1a0, the event 0x6bfa3f0c, the
// tracker's 0xf69850 / 0xf69950 / 0xf698d0, the processor lookup and State_TimeInPhase patched to logging stubs, on random drivers,
// requests, HeroStateTypes and damage applications. Compares the driver tail (+0x3a0..+0x488), the calls on the target and that
// HeroStateJumpLocal_OnEnter ran between the two halves. Needs the game files.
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
  bool isAir = true, synced = false, hasDmg = true, hasXf = true, resolves = true;
  int jumpEnters = 0;
  uint8_t mid[0x488] = {};
  alignas(16) uint8_t tgtActor[0x20] = {}, event[0x200] = {};
  alignas(16) Mat4 tgtXf{};
  uint8_t fill = 0;           // what the location stubs write
  std::vector<uint32_t> log;  // the original's target calls
} c;
enum : uint32_t { kSpace = 1, kSpaceSub, kCamera, kEvent, kTrack, kTrackSub, kTrackNone, kFace };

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
MSABI void* s_proc(void*, int) { return c.proc; }
MSABI uint64_t s_procClass(void*) { return 0x1234; }
MSABI bool s_isA(uint64_t ci, uint64_t want) { return ci == want; }
MSABI void* s_null(void*) { return nullptr; }
MSABI void* s_target(const uint32_t* h) {
  need(h == reinterpret_cast<const uint32_t*>(c.drv + 0x3a0) || h == reinterpret_cast<const uint32_t*>(c.drv + 0x3ac));
  return c.resolves ? c.tgtActor : nullptr;
}
// 0x2afae80(space, transform, identity, 0) / 0x2afa600(space, transform, subLocation, ""): the target's location.
MSABI void s_space(uint8_t* space, void* xf, void*, uint64_t zero) {
  need(space == c.drv + 0x3b0 && xf == &c.tgtXf && zero == 0);
  c.log.push_back(kSpace);
  std::memset(space, c.fill, 0x28);
}
MSABI void s_spaceSub(uint8_t* space, void* xf, uint32_t sub, const char* name) {
  need(space == c.drv + 0x3b0 && xf == &c.tgtXf && name[0] == 0);
  c.log.push_back(kSpaceSub), c.log.push_back(sub);
  std::memset(space, uint8_t(c.fill + 1), 0x28);
}
MSABI void s_camera(void* cam, void* target) {  // 0x103b1a0([cache+0x110], the target's actor)
  need(cam == c.cam);
  c.log.push_back(kCamera), c.log.push_back(target != nullptr);
}
MSABI uint32_t* s_ownerId(void*, uint32_t* out) {
  *out = 0x77;
  return out;
}
MSABI void* s_event(void*, uint32_t name, uint32_t owner) {  // 0x2a3eea0(0xbb51c20, 0x6bfa3f0c, the hero, ...)
  need(name == 0x6bfa3f0c && owner == 0x77);
  c.log.push_back(kEvent);
  return c.event;
}
MSABI void s_track(void* c118, uint32_t target, uint32_t sub, uint64_t, uint64_t, uint64_t) {  // 0xf69950
  need(c118 == c.cam && sub == 0);
  c.log.push_back(kTrack), c.log.push_back(target);
}
MSABI void s_trackSub(void* c118, uint32_t target, uint32_t sub, uint64_t, uint64_t, uint64_t) {  // 0xf698d0
  need(c118 == c.cam);
  c.log.push_back(kTrackSub), c.log.push_back(target), c.log.push_back(sub);
}
MSABI void s_trackNone(void*, uint64_t, uint64_t, uint64_t) { c.log.push_back(kTrackNone); }  // 0xf69850

MSABI void s_face(void* drv, uint8_t force) {  // 0x1246ca0, the OnEnter's tail jump (state_melee_air_oracle has it)
  need(drv == c.drv && force == 1);
  c.log.push_back(kFace);
}

struct PreCalls final : MeleeAirEnterPreCalls {
  std::vector<uint32_t> log;
  void TargetSpace(uint8_t* space, uint32_t, uint32_t sub) override {
    if (!c.resolves) return;
    if (sub) {
      log.push_back(kSpaceSub), log.push_back(sub);
      std::memset(space, uint8_t(c.fill + 1), 0x28);
    } else {
      log.push_back(kSpace);
      std::memset(space, c.fill, 0x28);
    }
  }
};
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
  o.exe.patch_jump(0xf69850, (const void*)&s_trackNone);
  o.exe.patch_jump(0xf69950, (const void*)&s_track);
  o.exe.patch_jump(0xf698d0, (const void*)&s_trackSub);
  o.exe.patch_jump(0x2afae80, (const void*)&s_space);
  o.exe.patch_jump(0x2afa600, (const void*)&s_spaceSub);
  o.exe.patch_jump(0x103b1a0, (const void*)&s_camera);
  o.exe.patch_jump(0x29ba730, (const void*)&s_ownerId);
  o.exe.patch_jump(0x2a3eea0, (const void*)&s_event);
  o.exe.patch_jump(0x1246ca0, (const void*)&s_face);
  o.exe.patch_jump(0x36743a0, (const void*)&s_proc);
  o.exe.patch_jump(0x29ba530, (const void*)&s_isA);
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_null);
  o.exe.patch_jump(0x28a8970, (const void*)&s_target);
  put<uint64_t>(c.tgtActor, uint64_t(&c.tgtXf));
  o.exe.patch_jump(0x3673d20, (const void*)&s_tip);
  c.hstVt[0x40 / 8] = (const void*)&s_hstIsA;
  c.dmgVt[0x40 / 8] = (const void*)&s_dmgIsA;
  c.procVt[0x48 / 8] = (const void*)&s_procClass;
  put<uint64_t>(c.hst, uint64_t(c.hstVt));
  put<uint64_t>(c.dmg, uint64_t(c.dmgVt));
  put<uint64_t>(c.proc, uint64_t(c.procVt));
  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x12444a0);

  int nKeep = 0, nSynced = 0, nDir = 0, nOne = 0, nTwo = 0, nSub = 0, nGone = 0, nJump = 0;
  alignas(16) uint8_t start[0x488], want[0x488];
  for (int i = 0; i < n; ++i) {
    for (size_t b = 0x18; b < 0x488; b++) c.drv[b] = uint8_t(r.next());
    put<uint64_t>(c.drv + 0x10, uint64_t(c.actor));
    put<uint64_t>(c.drv + 0x128, uint64_t(c.cache));
    put<uint64_t>(c.cache + 0x108, uint64_t(c.cam));
    put<uint64_t>(c.cache + 0x178, uint64_t(c.cam));
    put<uint64_t>(c.cache + 0xd8, uint64_t(c.cam));
    put<uint64_t>(c.cache + 0x118, uint64_t(c.cam));
    put<uint64_t>(c.cache + 0x110, uint64_t(c.cam));
    c.hasXf = r.chance(95);
    put<uint64_t>(c.actor, c.hasXf ? uint64_t(&c.xf) : 0);
    for (int q = 0; q < 4; q++) c.xf.r[q] = {r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1), 0};
    // the move: its targets (the first never null: a WAM target list holds handles), its HeroStateType and damage application
    const int32_t count = r.chance(40) ? 0 : r.chance(70) ? 1 : int32_t(r.next() % 5) - 1;
    int32_t targets[2] = {int32_t(r.next() | 1), int32_t(r.next())};
    std::memcpy(c.move + 0x60, targets, 8);
    put<int32_t>(c.move + 0x68, count);
    c.resolves = r.chance(85);
    c.fill = uint8_t(r.next());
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
    hst.isJumpToAir = uint8_t(r.chance(40));
    hst.f41 = uint8_t(r.chance(30));
    std::memcpy(c.hst + 0x28, reinterpret_cast<const uint8_t*>(&hst) + 0x28, 0x70 - 0x28);
    // the request
    MeleeAirData d;
    for (size_t b = 0; b < sizeof d; b++) reinterpret_cast<uint8_t*>(&d)[b] = uint8_t(r.next());
    d.dir = r.chance(30) ? Vec3{0, 0, 0} : r.chance(5) ? Vec3{NAN, 0, 0} : Vec3{r.uni(-1, 1), 0, r.uni(-1, 1)};
    d.fb6 = r.chance(70) ? 0 : 1;
    if (r.chance(50)) d.subLocation = 0;

    std::memcpy(start, c.drv, sizeof start);
    c.jumpEnters = 0;
    c.log.clear();
    o_enter(c.drv, &d);
    need(c.jumpEnters == 1);
    std::memcpy(want, c.drv, sizeof want);
    const uint8_t* mid = c.mid;
    // the port: the first half against the original's driver at its HeroStateJumpLocal_OnEnter, the second after it
    std::memcpy(c.drv, start, sizeof start);
    MeleeAirTail& t = *reinterpret_cast<MeleeAirTail*>(c.drv + 0x3a0);
    const Vec3 row2 = c.hasXf ? Vec3{c.xf.r[2].x, c.xf.r[2].y, c.xf.r[2].z} : o.exe.ref<Vec3>(0xa019980 + 0x20);
    PreCalls pre;
    MeleeAirEnterPre(t, d, c.isAir ? &hst : nullptr, row2, targets, count, pre);
    k.eq_bytes({c.drv + 0x3a0, 0xe8}, {mid + 0x3a0, 0xe8}, "0x12444a0 before HeroStateJumpLocal_OnEnter", i);
    // The original's calls on the target: its location before the jump's enter; after it the combat camera's 0x103b1a0 and the
    // event 0x6bfa3f0c of an IsJumpToAir type, then the tracker [cache+0x118] (0xf69950 / 0xf698d0 on the first target, 0xf69850
    // without targets for a type with +0x41).
    std::vector<uint32_t> tail;
    if (c.isAir && hst.isJumpToAir) tail.insert(tail.end(), {kCamera, uint32_t(c.resolves), kEvent});
    if (t.targetCount > 0) {
      if (t.subLocation) tail.insert(tail.end(), {kTrackSub, uint32_t(t.targets[0]), t.subLocation});
      else tail.insert(tail.end(), {kTrack, uint32_t(t.targets[0])});
    } else if (c.isAir && hst.f41) {
      tail.push_back(kTrackNone);
    }
    tail.push_back(kFace);
    pre.log.insert(pre.log.end(), tail.begin(), tail.end());
    k.eq_bytes({reinterpret_cast<const uint8_t*>(pre.log.data()), pre.log.size() * 4},
               {reinterpret_cast<const uint8_t*>(c.log.data()), c.log.size() * 4}, "0x12444a0 target calls", i);
    nOne += t.targetCount == 1, nTwo += t.targetCount == 2, nSub += t.targetCount == 1 && t.subLocation != 0;
    nGone += t.targetCount == 1 && !c.resolves, nJump += c.isAir && hst.isJumpToAir;
    std::memcpy(c.drv, mid, sizeof c.mid);
    MeleeAirEnterPost(t, c.hasDmg && c.synced, d);
    k.eq_bytes({c.drv + 0x3a0, 0xe8}, {want + 0x3a0, 0xe8}, "0x12444a0 tail", i);
    nKeep += (t.flags & 0x10) != 0;
    nSynced += (t.flags & 4) != 0;
    nDir += d.dir.x == 0.0f && d.dir.z == 0.0f;
  }
  std::fprintf(stderr, "0x12444a0: %d keeping momentum, %d synced damage, %d zero directions; %d with one target (%d with a "
               "sub-location, %d not resolving), %d with two, %d jump-to-air types\n", nKeep, nSynced, nDir, nOne, nSub, nGone, nTwo,
               nJump);
  return k.report();
}
