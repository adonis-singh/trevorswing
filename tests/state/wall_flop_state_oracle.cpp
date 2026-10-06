// Oracle test of HeroStateWallFlop / HeroStateWallFlopLocal (port/state/wall_flop.cpp) on random processor and driver
// states, requests, transforms and callee answers. From Spider-Man2.exe as they are: the processor's OnEnter 0x133ea40
// (BasisFromDirectionPos 0x311dad0 real), OnExit 0x133f010 and batch 0x133f2a0 (MoveTowardsVec 0x3113f10 and
// MoveTowards 0x3113c10 real); the driver's OnEnter 0x133f5b0 (0x107dad0 real), vf12 0x133f7a0 and OnExit 0x133f760.
// Every other callee is a logging stub. Compares the call logs, the results and the processor / driver bytes.
// DUMP=1 prints the first differing pair of logs.
// Usage: state_wall_flop_state_oracle <recordings dir> <test set file> [cases]
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <vector>

#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include "msm2/state_wall_flop.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;
#define MSABI __attribute__((ms_abi))

namespace {

uint64_t rng = 0x5eed0f10bull;
uint64_t next() {
  uint64_t z = (rng += 0x9e3779b97f4a7c15ull);
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
  return z ^ (z >> 31);
}
bool chance(int pct) { return int(next() % 100) < pct; }
uint32_t fb(float f) { return std::bit_cast<uint32_t>(f); }
float uni(float a, float b) { return a + (b - a) * float((next() >> 40) * 0x1p-24); }
float val(float a, float b) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 3.0f, 1e30f, -1e30f, INFINITY, NAN};
  return chance(3) ? k[next() % 10] : uni(a, b);
}
Vec3 vec(float a, float b) { return {val(a, b), val(a, b), val(a, b)}; }
template <class T> void put(uint8_t* p, uint32_t off, T v) { std::memcpy(p + off, &v, sizeof v); }
template <class T> T get(const uint8_t* p, uint32_t off) { T v; std::memcpy(&v, p + off, sizeof v); return v; }

const uint8_t* base;
alignas(16) uint8_t proc[0x148], drv[0x158], cache[0x300], graph[0x100], moverObj[0x10], macro[8], camObj[8],
    tmObj[8], cfgMgr[0x50], cfgPtr[8], heroCfg[0x1100], hunter[8], mm[8], rider[8], eventObj[0x100], packet[0x298];
// The actor's transform block: the matrix, then (+0x70..+0x78) its scales.
alignas(16) struct { Mat4 m; uint8_t pad[0x40]; } actorBlock;
Mat4& actorXf = actorBlock.m;
struct Actor { const Mat4* xf; uint8_t pad[0x80]; uint16_t count; uint8_t pad2[6]; } actor;
void *moverVt[0x20], *macroVt[0x10], *camVt[0x20], *tmVt[0x20];
alignas(16) WallFlopRequest req;
const uint32_t stateId = 0x5a5a1234;
const uint64_t shakeAsset = 0xa37eda1d1357005dull;

struct Case {
  bool hasActor, done, fall, hunter;
  float value, dur, tis;
  Vec3 vel, pos;
} k;
std::vector<uint32_t> calls[2];
int side;
void add(std::initializer_list<uint32_t> w) { calls[side].insert(calls[side].end(), w); }
void addVec(const Vec3& v) { add({fb(v.x), fb(v.y), fb(v.z)}); }
void addMat(const Mat4& m) { for (int r = 0; r < 4; ++r) add({fb(m.r[r].x), fb(m.r[r].y), fb(m.r[r].z), fb(m.r[r].w)}); }
uint32_t handleOf(const uint8_t* h) { return get<uint32_t>(h, 0) * 2654435761u ^ get<uint32_t>(h, 4); }
// The rider's turn and move as both sides answer them.
Vec3 riderDir(const Vec3& p, const Vec3& d) { return {d.z + p.x * 0.001f, d.y, -d.x + p.z * 0.001f}; }
Vec3 riderPoint(const Vec3& p) { return {p.x + 0.25f, p.y, p.z - 0.125f}; }

// ---- exe side
MSABI void n_stateEnter(void* s) { if (s != proc) std::abort(); add({1}); }
MSABI uint32_t* n_handleId(const uint8_t* h, uint32_t* out) { add({2}); *out = handleOf(h); return out; }
MSABI void n_restart(void* g, uint32_t layer) { if (g != graph || layer) std::abort(); add({3}); }
MSABI void n_setVar(void* g, uint32_t n, uint32_t v) { if (g != graph) std::abort(); add({4, n, v}); }
MSABI void* n_request(void* g, uint32_t* out, uint32_t cls, uint32_t a4, float a5, uint64_t a6) {
  if (g != graph || a4 || a5 != -1.0f || (a6 & 0xff)) std::abort();
  add({5, cls});
  *out = 77;
  return out;
}
MSABI float n_actorValue(void* a, uint32_t hash, uint64_t z) { if (a != &actor || (z & 0xff)) std::abort(); add({6, hash}); return k.value; }
MSABI float n_dur(void* g, uint32_t layer) { if (g != graph || layer) std::abort(); add({7}); return k.dur; }
MSABI void n_moverFlags(void* a) { if (a != &actor) std::abort(); add({8}); }
MSABI void n_f5c8(void* m, float a, float b, float c) { if (m != moverObj) std::abort(); add({9, fb(a), fb(b), fb(c)}); }
MSABI Vec3* n_vel(void* m, Vec3* out, uint64_t sub) { if (m != moverObj) std::abort(); add({10, uint32_t(sub & 0xff)}); *out = k.vel; return out; }
MSABI const uint32_t* n_stateId(void* s, uint32_t* out) { (void)s; *out = stateId; return out; }
MSABI uint8_t* n_event(void* mgr, uint32_t type, uint32_t id) {
  if (mgr != base + 0xbb51c20 || id != stateId) std::abort();
  add({11, type});
  return eventObj;
}
MSABI void n_eventXf(void* e, const Mat4* m, uint64_t one) { if (e != eventObj + 0x48 || (one & 0xff) != 1) std::abort(); add({12}); addMat(*m); }
MSABI void n_macroSet(void* m, uint32_t b) { if (m != macro) std::abort(); add({13, b}); }
MSABI void n_macroClear(void* m, uint32_t b) { if (m != macro) std::abort(); add({14, b}); }
MSABI uint8_t* n_damage(void* mgr, const uint32_t* id, const Vec3* n, const Vec3* p, const Vec3* away) {
  if (mgr != base + 0xa053210 || *id != stateId) std::abort();
  add({15}); addVec(*n); addVec(*p); addVec(*away);
  std::memset(packet, 0, sizeof packet);
  return packet;
}
MSABI void n_procExit(void* s) { if (s != proc) std::abort(); add({16}); }
MSABI void n_moverFlagsClear(void* a) { if (a != &actor) std::abort(); add({17}); }
MSABI const void* n_findComp(void*, const void* cls) { if (cls != base + 0xc22cdf0) std::abort(); return rider; }
MSABI const Vec3* n_actorPos(void* s) { (void)s; add({18}); return &k.pos; }
MSABI Vec3* n_riderDir(void* r, Vec3* out, const Vec3* p, const Vec3* d) { if (r != rider) std::abort(); add({19}); addVec(*d); *out = riderDir(*p, *d); return out; }
MSABI Vec3* n_riderPoint(void* r, Vec3* out, const Vec3* p) { if (r != rider) std::abort(); add({20}); addVec(*p); *out = riderPoint(*p); return out; }
MSABI float n_tip(void* s, uint64_t z) { (void)s; if (z & 0xffffffff) std::abort(); add({21}); return k.tis; }
MSABI void n_move(void* s, const Vec3* d, const Vec3* f, uint64_t face) { if (s != proc || (face & 0xff)) std::abort(); add({22}); addVec(*d); addVec(*f); }
MSABI void n_feet(void* m, const Vec3* v, uint64_t w, float rate, uint64_t b1, uint64_t c) {
  if (m != mm || (w & 0xff) != 1 || rate != 0.0f || (b1 & 0xff) != 1 || (c & 0xff)) std::abort();
  add({23}); addVec(*v);
}
MSABI void n_lift(void* m, const Vec3* v, uint64_t w, float rate, uint64_t b1) {
  if (m != mm || (w & 0xff) != 1 || rate != 0.0f || (b1 & 0xff) != 1) std::abort();
  add({23}); addVec(*v);
}
MSABI void n_drvEnter(void* d, const void*) { if (d != drv) std::abort(); add({30}); }
MSABI void* n_shake(void* c, uint32_t* out, uint64_t asset, const char* name, uint64_t stop, uint64_t flag) {
  if (c != camObj || std::strcmp(name, "Wall Flop Impact")) std::abort();
  add({31, uint32_t(asset), uint32_t(asset >> 32), uint32_t(stop & 0xff), uint32_t(flag & 0xff)});
  *out = 0;
  return out;
}
MSABI void n_hunterWanted(void* h, const Vec3* v) { if (h != hunter) std::abort(); add({32}); addVec(*v); }
MSABI bool n_layerDone(void* d, uint64_t z) { if (d != drv || (z & 0xffffffff)) std::abort(); add({33}); return k.done; }
MSABI bool n_fall(void* t, const Vec3* v, uint64_t force, uint64_t req) { if (t != tmObj || (force & 0xff) != 1 || req) std::abort(); add({34}); addVec(*v); return k.fall; }
MSABI void n_drvExit(void* d) { if (d != drv) std::abort(); add({35}); }
MSABI void n_hunterExit(void* h) { if (h != hunter) std::abort(); add({36}); }

// ---- port side
struct ProcEnter final : WallFlopProcEnterCalls {
  void StateOnEnter() override { add({1}); }
  const Mat4& Transform() override { return k.hasActor ? actorXf : ts::Oracle::get().exe.ref<Mat4>(0xa019980); }
  uint32_t HandleId(const uint8_t* h) override { add({2}); return handleOf(h); }
  void GraphRestart() override { add({3}); }
  void SetGraphVar(uint32_t n, uint32_t v) override { add({4, n, v}); }
  void GraphRequest(uint32_t cls) override { add({5, cls}); }
  float ActorValue(uint32_t hash) override { add({6, hash}); return k.value; }
  float LayerDuration() override { add({7}); return k.dur; }
  void MoverFlags() override { add({8}); }
  void MoverSetF5c8(float a, float b, float c) override { add({9, fb(a), fb(b), fb(c)}); }
  Vec3 MoverVelocity() override { add({10, 0}); return k.vel; }
  void ImpactEffect(const Mat4& m) override { add({11, 0xaa3f038b}); add({12}); addMat(m); }
  void MacroSet(uint32_t b) override { add({13, b}); }
  void SelfDamage(const Vec3& n, const Vec3& p, const Vec3& away, uint32_t handle, float c6) override {
    add({15}); addVec(n); addVec(p); addVec(away);
    std::memset(packet, 0, sizeof packet);
    put<uint32_t>(packet, 0x138, handle);
    put<uint64_t>(packet, 8, 0x9600);
    put<uint64_t>(packet, 0x18, 0x9600);
    put<float>(packet, 0x144, c6);
    put<uint32_t>(packet, 0x13c, 7);
    put<uint32_t>(packet, 0x150, 0);
  }
} procEnter;
struct ProcExit final : WallFlopProcExitCalls {
  void BaseOnExit() override { add({16}); }
  void MoverFlagsClear() override { add({17}); }
  void MacroClear(uint32_t b) override { add({14, b}); }
} procExit;
struct Batch final : WallFlopBatchCalls {
  Vec3 ActorPosition() override { add({18}); return k.pos; }
  Vec3 PlatformDir(const Vec3& p, const Vec3& d) override { add({19}); addVec(d); return riderDir(p, d); }
  Vec3 PlatformPoint(const Vec3& p) override { add({20}); addVec(p); return riderPoint(p); }
  float TimeInPhase() override { add({21}); return k.tis; }
  const Mat4& Transform() override { return k.hasActor ? actorXf : ts::Oracle::get().exe.ref<Mat4>(0xa019980); }
  void HeroMove(const Vec3& d, const Vec3& f) override { add({22}); addVec(d); addVec(f); }
  void WallFeet(const Vec3& v) override { for (int i = 0; i < 3; ++i) { add({23}); addVec(v); } }
} batch;
struct DrvEnter final : WallFlopDriverEnterCalls {
  void BaseOnEnter() override { add({30}); }
  const uint8_t* Actor() override { return k.hasActor ? reinterpret_cast<const uint8_t*>(&actorBlock) : nullptr; }
  void CameraShake() override { add({31, uint32_t(shakeAsset), uint32_t(shakeAsset >> 32), 1, 0}); }
  void HunterWanted(const Vec3& v) override { add({32}); addVec(v); }
} drvEnter;
struct Check final : WallFlopCheckCalls {
  bool LayerDone() override { add({33}); return k.done; }
  Vec3 MoverVelocity() override { add({10, 1}); return k.vel; }
  bool Fall(const Vec3& v) override { add({34}); addVec(v); return k.fall; }
} check;
struct DrvExit final : WallFlopDriverExitCalls {
  void BaseLocalOnExit() override { add({35}); }
  bool HasHunter() override { return k.hunter; }
  void HunterExit() override { add({36}); }
} drvExit;

void randomState(uint8_t* p, size_t n) {
  for (size_t i = 0; i + 4 <= n; i += 4) put<float>(p, uint32_t(i), val(-20, 20));
}

void setup() {
  // processor: +0x10 the actor, +0x18 rate, +0xf0 the cache
  put(proc, 0x10, (void*)&actor);
  put(proc, 0xf0, (void*)cache);
  put(drv, 0x10, (void*)&actor);
  put(drv, 0x110, (void*)tmObj);
  put(drv, 0x128, (void*)cache);
  actor.xf = k.hasActor ? &actorXf : nullptr;
  actor.count = 1;
  put(cache, 0x50, (void*)graph);
  put(cache, 0x80, (void*)cfgMgr);
  put(cache, 0xa8, (void*)macro);
  put(cache, 0xf0, (void*)mm);
  put(cache, 0xf8, (void*)moverObj);
  put(cache, 0x108, (void*)camObj);
  put(cache, 0x288, k.hunter ? (void*)hunter : nullptr);
  put(moverObj, 0, (void*)moverVt);
  put(macro, 0, (void*)macroVt);
  put(camObj, 0, (void*)camVt);
  put(tmObj, 0, (void*)tmVt);
  put(cfgMgr, 0x48, (void*)cfgPtr);
  put(cfgPtr, 0, (void*)heroCfg);
  put<uint64_t>(heroCfg, 0xe28 + 0x1c4, shakeAsset);
}

alignas(16) uint8_t teb[0x2000], tls[0x200];
void* tlsvec[4];
void threadSetup() {
  const uint64_t self = reinterpret_cast<uint64_t>(teb);
  std::memcpy(teb + 0x30, &self, 8);
  put<int32_t>(tls, 0x160, 0x7fffffff);
  for (auto& v : tlsvec) v = tls;
  void* tv = tlsvec;
  std::memcpy(teb + 0x58, &tv, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) std::abort();
}

enum Fn { kPEnter, kPExit, kBatch, kDEnter, kDCheck, kDExit, kFns };

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  threadSetup();
  const int n = argc > 3 ? std::atoi(argv[3]) : 100000;
  base = &o.exe.ref<uint8_t>(0);
  o.exe.ref<Mat4>(0xa019980) = Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  const std::pair<uint32_t, const void*> patches[] = {
      {0x3673ab0, (const void*)n_stateEnter}, {0x34d2e50, (const void*)n_handleId},  {0x28cb150, (const void*)n_restart},
      {0x28ce990, (const void*)n_setVar},     {0x28c7080, (const void*)n_request},   {0x3256ed0, (const void*)n_actorValue},
      {0x28cc330, (const void*)n_dur},        {0x119e1c0, (const void*)n_moverFlags}, {0x3514e50, (const void*)n_f5c8},
      {0x29ba730, (const void*)n_stateId},    {0x2a3eea0, (const void*)n_event},     {0x2ffd8d0, (const void*)n_eventXf},
      {0x3409830, (const void*)n_damage},     {0x3674a80, (const void*)n_procExit},  {0x119e210, (const void*)n_moverFlagsClear},
      {0x29bd860, (const void*)n_findComp},   {0x29bea20, (const void*)n_findComp},  {0x29ba760, (const void*)n_actorPos},
      {0x3533ae0, (const void*)n_riderDir},   {0x3533c10, (const void*)n_riderPoint}, {0x3673d20, (const void*)n_tip},
      {0x119e880, (const void*)n_move},       {0x350d190, (const void*)n_feet},      {0x350d2f0, (const void*)n_lift},
      {0x350d030, (const void*)n_lift},       {0x3678b70, (const void*)n_drvEnter},  {0xf640c0, (const void*)n_hunterWanted},
      {0x3673dc0, (const void*)n_layerDone},  {0x119f330, (const void*)n_drvExit},   {0xf5dfe0, (const void*)n_hunterExit},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  moverVt[0x80 / 8] = (void*)n_vel;
  macroVt[0x50 / 8] = (void*)n_macroSet; macroVt[0x58 / 8] = (void*)n_macroClear;
  camVt[0xc0 / 8] = (void*)n_shake;
  tmVt[0xb0 / 8] = (void*)n_fall;

  auto oPEnter = o.fn<MSABI void (*)(void*, const void*)>(0x133ea40);
  auto oPExit = o.fn<MSABI void (*)(void*, const void*, const void*)>(0x133f010);
  auto oBatch = o.fn<MSABI void (*)(void*, float)>(0x133f2a0);
  auto oDEnter = o.fn<MSABI void (*)(void*, const void*)>(0x133f5b0);
  auto oDCheck = o.fn<MSABI bool (*)(void*)>(0x133f7a0);
  auto oDExit = o.fn<MSABI void (*)(void*, const void*)>(0x133f760);
  static const char* names[kFns] = {"proc OnEnter", "proc OnExit", "batch", "drv OnEnter", "drv vf12", "drv OnExit"};
  alignas(16) static uint8_t procE[sizeof proc], drvE[sizeof drv], procP[sizeof proc], drvP[sizeof drv],
      pktE[sizeof packet];
  uint64_t checks = 0, fails = 0;
  for (int i = 0; i < n; ++i) {
    for (int f = 0; f < kFns; ++f) {
      k.hasActor = chance(90);
      k.done = chance(60);
      k.fall = chance(80);
      k.hunter = f != kDEnter ? chance(90) : true;  // the driver OnEnter does not null-check [cache+0x288]
      k.value = chance(40) ? -1.0f : val(0, 2);
      k.dur = val(0, 3);
      k.tis = val(0, 2);
      k.vel = vec(-30, 30);
      if (chance(10)) k.vel.x = k.vel.z = 0.0f;
      k.pos = vec(-100, 100);
      for (int r = 0; r < 4; ++r) actorXf.r[r] = {val(-1, 1), val(-1, 1), val(-1, 1), r == 3 ? 1.0f : 0.0f};
      actorXf.r[3] = {val(-100, 100), val(-100, 100), val(-100, 100), 1.0f};
      put<float>(reinterpret_cast<uint8_t*>(&actorBlock), 0x78, val(0, 2));  // past the matrix: the actor's z scale
      randomState(proc, sizeof proc);
      randomState(drv, sizeof drv);
      req = WallFlopRequestBase(0x1234);
      req.pos = vec(-100, 100);
      req.normal = chance(10) ? Vec3{0, chance(50) ? 1.0f : 0.0f, 0} : vec(-1, 1);
      req.c6 = chance(30) ? -1.0f : val(-2, 5);
      for (auto& b : req.handle) b = uint8_t(next());
      setup();
      std::memcpy(procP, proc, sizeof proc); std::memcpy(drvP, drv, sizeof drv);
      calls[0].clear(); calls[1].clear();
      const float dt = chance(5) ? 0.0f : uni(0.001f, 0.05f);
      side = 1;
      uint32_t eret = 0;
      std::memset(packet, 0, sizeof packet);
      switch (f) {
        case kPEnter: oPEnter(proc, &req); break;
        case kPExit: oPExit(proc, nullptr, nullptr); break;
        case kBatch: oBatch(proc, dt); break;
        case kDEnter: oDEnter(drv, &req); break;
        case kDCheck: eret = oDCheck(drv); break;
        case kDExit: oDExit(drv, nullptr); break;
      }
      std::memcpy(procE, proc, sizeof proc); std::memcpy(drvE, drv, sizeof drv); std::memcpy(pktE, packet, sizeof packet);
      std::memcpy(proc, procP, sizeof proc); std::memcpy(drv, drvP, sizeof drv);
      std::memset(packet, 0, sizeof packet);
      side = 0;
      auto& PT = *reinterpret_cast<WallFlopProcTail*>(proc + 0x100);
      auto& DT = *reinterpret_cast<WallFlopDriverTail*>(drv + 0x140);
      uint32_t pret = 0;
      switch (f) {
        case kPEnter: WallFlopProcOnEnter(PT, req, procEnter); break;
        case kPExit: WallFlopProcOnExit(procExit); break;
        case kBatch: WallFlopBatch(PT, dt, batch); break;
        case kDEnter: WallFlopDriverOnEnter(DT, req, drvEnter); break;
        case kDCheck: pret = WallFlopCheck(DT, check); break;
        case kDExit: WallFlopDriverOnExit(drvExit); break;
      }
      // The exe writes its packet fields with ORs into the stub's zeroed packet; the port side writes the same words.
      checks += 4;
      const bool bad = calls[0] != calls[1] || pret != eret || std::memcmp(proc, procE, sizeof proc) ||
                       std::memcmp(drv, drvE, sizeof drv) || std::memcmp(packet, pktE, sizeof packet);
      if (bad && fails++ < 8) {
        std::printf("FAIL %s case %d (ret %x/%x)\n", names[f], i, pret, eret);
        if (getenv("DUMP")) {
          for (int s = 0; s < 2; ++s) { std::printf(s ? " exe:" : "port:"); for (uint32_t x : calls[s]) std::printf(" %x", x); std::printf("\n"); }
          for (size_t b = 0; b < sizeof proc; ++b) if (proc[b] != procE[b]) std::printf("  proc +%zx port %02x exe %02x\n", b, proc[b], procE[b]);
          for (size_t b = 0; b < sizeof drv; ++b) if (drv[b] != drvE[b]) std::printf("  drv +%zx port %02x exe %02x\n", b, drv[b], drvE[b]);
          for (size_t b = 0; b < sizeof packet; ++b) if (packet[b] != pktE[b]) std::printf("  pkt +%zx port %02x exe %02x\n", b, packet[b], pktE[b]);
        }
      }
    }
  }
  std::printf("wall_flop_state_oracle: %d cases x %d functions, %llu checks, %llu mismatches\n", n, int(kFns),
              (unsigned long long)checks, (unsigned long long)fails);
  return fails ? 1 : 0;
}
