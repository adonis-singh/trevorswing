// Oracle test of HeroStateJumpLand (port/state/jump_land.cpp) on random object bytes and callee answers.
// Driver: transitions vf12 0x12e61d0 with its own vf52 0x12e69f0 and 0x1134ec0 real; every other callee is a
// logging stub (the processor component and its anim, the clip lookup, ranges and release, the graph's handle,
// time and event, 0x115e000, the time in state, the mover velocity, driver vf37 and vf45, and the 24
// HeroTransitionManager slots with their arguments). OnEnter 0x12e6080, reset 0x12e6010, vf51 0x12e6a70 and the
// event handler 0x12e6e70.
// Processor: OnEnter 0x12e5cf0, reset 0x12e5cb0, OnExit 0x12e5e80, vf21 0x12e5ef0, vf25 0x12e5ec0, with the Run
// base, the flag component, the combat check, the run-landing limits and the graph as logging stubs.
// Compares the results, the call logs and the object bytes.
// Needs the game files. Usage: state_jump_land_oracle <recordings dir> <test set file> [cases]
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN, 1e-41f};
  return k[r.next() % 11];
}
float val(Rng& r, float a, float b) { return r.chance(5) ? ext(r) : r.uni(a, b); }
float near(Rng& r, float t, float w) { return r.chance(10) ? t : r.chance(5) ? ext(r) : r.uni(t - w, t + w); }

enum Call : uint32_t {
  kProcAnim, kClipLookup, kRange, kClipRelease, kGraphTime, kGraphEvent, kReady, kTis, kVel, kVf37, kJump, kTm,
  kRunEnter, kRunReset, kRunExit, kRunAnim, kRunVf25, kFlag, kSetFlag, kClearFlag, kCombat, kLimits, kGraphVar,
  kGraphHas, kCamBlend, kSubscribe, kSetA58, kIndoors, kTm2a8, kTrkJumped, kRunJump, kCount
};

// The TM slots the check calls, in its order; the case's taker answers true.
constexpr uint32_t kSlots[] = {0x1c0, 0xf8,  0x1f8, 0x170, 0xc8,  0x330, 0x6f8, 0x700, 0xb0,  0x78,  0x260, 0x270,
                               0x3e0, 0x490, 0x688, 0x7c0, 0x640, 0x6b8, 0x6f0, 0x68,  0x6e8, 0x250, 0x70};
constexpr int kNoSlot = 0x7fff;
constexpr uint32_t kClipH = 0x5150, kCurH = 0x6160;

struct Ctx {
  const uint8_t* base = nullptr;
  std::vector<uint8_t> log[2];
  int cnt[kCount] = {};
  int took[0x800 / 8] = {};
  // Answers.
  int taker;  // TM slot answering true, kNoSlot for none
  bool jump, vf37, ready, gev, clipOk, curOk;
  uint32_t procAnim, curAnim;
  float r1, r2, gt[2], tis[2];
  int gtN, tisN;
  Vec3 vel;
  const void* drvVt[0x40] = {};
  const void* procVt[0x20] = {};
  const void* tmVt[0x100] = {};
  const void* moverVt[0x20] = {};
  // Processor and enter answers.
  uint8_t runByte, flag, combat, graphHas, runVf25;
  uint32_t runAnim, evType;
  bool indoors, tm2a8, runJump;
  float limFall, limSpeed;
  uint8_t* portObj;  // the port's copy, which its Run base stubs write
  const void* flagsVt[0x10] = {};
  const void* evVt[0x4] = {};
  alignas(16) uint8_t lp[0x1a0] = {}, pcache[0x2e0] = {}, flags[0x10] = {}, comp2a8[0x60] = {}, d8b[0x10] = {},
                      owner[0x10] = {}, o2d8[0x250] = {}, pgraph[0x10] = {}, data[0x5c] = {}, cam[0x790] = {},
                      ev[0x150] = {};
  alignas(16) uint8_t drv[0x378] = {}, proc[0x10] = {}, actor[0x100] = {}, tm[0x10] = {}, cache[0x260] = {}, trk[0x10] = {},
                      graph[0x100] = {}, mover[0x10] = {}, lock128[0x70] = {}, d8[0x10] = {}, clipInst[0x410] = {},
                      curInst[0x10] = {};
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
template <class T>
T get(const uint8_t* at) {
  T v;
  std::memcpy(&v, at, sizeof v);
  return v;
}
void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}

bool tm(int who, uint32_t slot) {
  call(who, kTm), val(who, slot);
  const bool took = int(slot) == c.taker;
  if (who && took) c.took[slot / 8]++;
  return took;
}
void logStrafeStand(int who, const uint8_t* m) {
  uint8_t b[0x16];
  std::memcpy(b, m, sizeof b);
  b[2] = b[3] = b[0xa] = b[0xb] = 0;
  put_bytes(who, b, sizeof b);
}

// ---- the original's callees ----
MSABI void* s_comp(uint8_t* at, const uint8_t* cls) {
  need((at == c.actor + 0x80 || at == c.actor + 0x58) && cls == c.base + 0xb246af0);
  return c.proc;
}
MSABI uint32_t s_procAnim(void* p) { return need(p == c.proc), call(1, kProcAnim), c.procAnim; }
MSABI void s_clipLookup(void* g, uint32_t* h, uint32_t anim, uint64_t z) {
  need(g == c.graph && z == 0);
  call(1, kClipLookup), val(1, anim);
  *h = kClipH;
}
MSABI void* s_registry(void*, uint32_t h) {
  if (h == kClipH) return c.clipOk ? c.clipInst : nullptr;
  need(h == kCurH);
  return c.curOk ? c.curInst : nullptr;
}
MSABI float s_range(void* actor, void* inst, uint32_t key) {
  need(actor == c.actor && inst == c.clipInst);
  call(1, kRange), val(1, key);
  return key == 0x3bff28c9 ? c.r1 : c.r2;
}
MSABI void s_clipRelease(void* g, uint32_t h) { need(g == c.graph), call(1, kClipRelease), val(1, h); }
MSABI void* s_handleGet(uint8_t* at, uint32_t* h, uint64_t) {
  need(at == c.graph + 0x70);
  *h = kCurH;
  return h;
}
MSABI float s_graphTime(void* g, uint64_t z) {
  need(g == c.graph && uint32_t(z) == 0);
  call(1, kGraphTime);
  return c.gt[c.gtN++ & 1];
}
MSABI bool s_graphEvent(void* g, uint64_t z) {
  need(g == c.graph && uint32_t(z) == 0);
  return call(1, kGraphEvent), c.gev;
}
MSABI bool s_ready(void* x) { return need(x == c.d8), call(1, kReady), c.ready; }
MSABI float s_tis(void* d) { return need(d == c.drv), call(1, kTis), c.tis[c.tisN++ & 1]; }
MSABI float* s_vel(void* m, float* out, uint32_t f) {
  need(m == c.mover);
  call(1, kVel), val(1, f);
  std::memcpy(out, &c.vel, 12);
  return out;
}
MSABI bool s_vf37(void* d) { return need(d == c.drv), call(1, kVf37), c.vf37; }
MSABI bool s_jump(void* d) { return need(d == c.drv), call(1, kJump), c.jump; }

#define TM_NOARG(off) \
  MSABI bool s_tm##off(void* t) { return need(t == c.tm), tm(1, 0x##off); }
TM_NOARG(1c0)
TM_NOARG(1f8)
TM_NOARG(78)
TM_NOARG(270)
TM_NOARG(7c0)
TM_NOARG(640)
TM_NOARG(250)
MSABI bool s_tmf8(void* t, uint32_t a) { return need(t == c.tm), val(1, a), tm(1, 0xf8); }
MSABI bool s_tm170(void* t, float a) { return need(t == c.tm), val(1, a), tm(1, 0x170); }
MSABI bool s_tmc8(void* t, float a, uint32_t b, uint32_t d) {
  return need(t == c.tm), val(1, a), val(1, b), val(1, d), tm(1, 0xc8);
}
MSABI bool s_tm330(void* t, uint32_t a) { return need(t == c.tm), val(1, a), tm(1, 0x330); }
MSABI bool s_tm6f8(void* t, uint32_t a, uint32_t b) { return need(t == c.tm), val(1, a), val(1, b), tm(1, 0x6f8); }
MSABI bool s_tm700(void* t, uint32_t a, uint32_t b, uint32_t d) {
  return need(t == c.tm), val(1, a), val(1, b), val(1, d), tm(1, 0x700);
}
MSABI bool s_tm688(void* t, uint32_t a, uint32_t b, uint32_t d) {
  return need(t == c.tm), val(1, a), val(1, b), val(1, d), tm(1, 0x688);
}
MSABI bool s_tmb0(void* t, const float* v, uint32_t a, uint32_t b) {
  need(t == c.tm);
  put_bytes(1, v, 12), val(1, a), val(1, b);
  return tm(1, 0xb0);
}
MSABI bool s_tm260(void* t, uint32_t a, uint32_t b) { return need(t == c.tm), val(1, a), val(1, b), tm(1, 0x260); }
MSABI bool s_tm3e0(void* t, uint32_t a, uint32_t b, uint32_t d) {
  return need(t == c.tm), val(1, a), val(1, b), val(1, d), tm(1, 0x3e0);
}
MSABI bool s_tm490(void* t, uint8_t a, uint32_t b, uint32_t d, uint8_t e, uint8_t f, uint8_t g) {
  need(t == c.tm);
  val(1, a), val(1, b), val(1, d), val(1, e), val(1, f), val(1, g);
  return tm(1, 0x490);
}
MSABI bool s_tm6b8(void* t, uint8_t a) { return need(t == c.tm), val(1, a), tm(1, 0x6b8); }
MSABI bool s_tm6f0(void* t, const uint8_t* m) { return need(t == c.tm), logStrafeStand(1, m), tm(1, 0x6f0); }
MSABI bool s_tm6e8(void* t, uint32_t a, uint32_t b, uint32_t d, uint8_t e, uint8_t f) {
  need(t == c.tm);
  val(1, a), val(1, b), val(1, d), val(1, e), val(1, f);
  return tm(1, 0x6e8);
}
MSABI bool s_tm68(void* t, uint8_t a, uint32_t b, uint32_t d, uint8_t bit, uint32_t anim, uint64_t q, float one,
                  uint8_t e, uint8_t f, uint8_t g, uint8_t h, float z, uint8_t i) {
  need(t == c.tm);
  val(1, a), val(1, b), val(1, d), val(1, bit), val(1, anim), val(1, q), val(1, one);
  val(1, e), val(1, f), val(1, g), val(1, h), val(1, z), val(1, i);
  return tm(1, 0x68);
}
MSABI bool s_tm70(void* t, uint32_t mode, uint32_t b, uint32_t d, uint8_t e, uint32_t h1, uint32_t h2, uint32_t h3,
                  float f1, uint8_t g, uint32_t h, float f2) {
  need(t == c.tm);
  val(1, mode), val(1, b), val(1, d), val(1, e), val(1, h1), val(1, h2), val(1, h3), val(1, f1), val(1, g);
  val(1, h), val(1, f2);
  return tm(1, 0x70);
}

// Processor and enter callees. The Run bases write runByte to +0x17f (processor) or +0x241 (driver), so the
// order of the overrides' own reads against them shows.
MSABI void s_runEnterP(uint8_t* p, const uint8_t* d) {
  need(p == c.lp && d == c.data);
  call(1, kRunEnter), p[0x17f] = c.runByte;
}
MSABI void s_runReset(uint8_t* p) { need(p == c.lp), call(1, kRunReset), p[0x17f] = c.runByte, p[0x197] = c.runByte; }
MSABI void s_runExit(uint8_t* p) { need(p == c.lp), call(1, kRunExit); }
MSABI uint32_t s_runAnim(uint8_t* p) { return need(p == c.lp), call(1, kRunAnim), c.runAnim; }
MSABI bool s_runVf25(uint8_t* p, float* out) {
  need(p == c.lp);
  call(1, kRunVf25), val(1, out != nullptr);
  return c.runVf25;
}
MSABI bool s_flag(void* f, uint32_t bit) { return need(f == c.flags), call(1, kFlag), val(1, bit), c.flag; }
MSABI void s_setFlag(void* f, uint32_t bit) { need(f == c.flags), call(1, kSetFlag), val(1, bit); }
MSABI void s_clearFlag(void* f, uint32_t bit) { need(f == c.flags), call(1, kClearFlag), val(1, bit); }
MSABI bool s_combat(void* x) { return need(x == c.d8b), call(1, kCombat), c.combat; }
MSABI void s_limits(void* o, float* fall, float* speed) {
  need(o == c.owner && *fall == 0.0f && *speed == 0.0f);
  call(1, kLimits);
  *fall = c.limFall, *speed = c.limSpeed;
}
MSABI void s_graphVar(void* g, uint32_t name, uint32_t v) {
  need(g == c.pgraph);
  call(1, kGraphVar), val(1, name), val(1, v);
}
MSABI bool s_graphHas(void* g, uint32_t a) { return need(g == c.pgraph), call(1, kGraphHas), val(1, a), c.graphHas; }
MSABI void s_runEnterD(uint8_t* d, const uint8_t* data) {
  need(d == c.drv && data == c.data);
  call(1, kRunEnter), d[0x241] = c.runByte;
}
MSABI void s_runResetD(uint8_t* d) { need(d == c.drv), call(1, kRunReset), d[0x243] = c.runByte, d[0x34f] = c.runByte; }
MSABI void s_camBlend(uint8_t* at, float w) {
  need(at == c.cam + 0x3a8);
  call(1, kCamBlend), val(1, w);
}
MSABI void s_subscribe(uint8_t* d, const uint8_t* desc) {
  need(d == c.drv);
  call(1, kSubscribe);
  val(1, get<uint64_t>(desc)), val(1, get<uint64_t>(desc + 0x8)), val(1, get<uint32_t>(desc + 0x10));
  val(1, get<uint64_t>(desc + 0x18)), val(1, get<uint64_t>(desc + 0x20)), val(1, get<uint32_t>(desc + 0x28));
}
MSABI uint32_t s_evType(void*) { return c.evType; }
MSABI void s_setA58(void* t, uint8_t b) { need(t == c.tm), call(1, kSetA58), val(1, b); }
MSABI bool s_indoors(void* t) { return need(t == c.tm), call(1, kIndoors), c.indoors; }
void logJumpData(int who, const SwingJumpData& j) {
  SwingJumpData m = j;
  m.pad3f = 0;
  put_bytes(who, &m, sizeof m);
}
MSABI bool s_tm2a8(void* t, uint8_t type, uint32_t flags, const void* dir, const SwingJumpData* d, float w) {
  need(t == c.tm);
  call(1, kTm2a8), val(1, type), val(1, flags), val(1, dir != nullptr), logJumpData(1, *d), val(1, w);
  return c.tm2a8;
}
MSABI void s_trkJumped(void* trk) { need(trk == c.trk), call(1, kTrkJumped); }
MSABI bool s_runJump(void* d) { return need(d == c.drv), call(1, kRunJump), c.runJump; }

// ---- the port's env: the same calls and answers ----
struct Port final : JumpLandCheckEnv {
  uint32_t ProcAnim() override { return call(0, kProcAnim), c.procAnim; }
  bool ClipRanges(uint32_t anim, float* end, float* fallFrom, float* length) override {
    call(0, kClipLookup), val(0, anim);
    if (c.clipOk) {
      call(0, kRange), val(0, 0x3bff28c9u);
      call(0, kRange), val(0, 0x4b4fc056u);
      *end = c.r1, *fallFrom = c.r2, *length = get<float>(c.clipInst + 0x400);
    }
    call(0, kClipRelease), val(0, kClipH);
    return c.clipOk;
  }
  uint32_t CurrentAnim() override { return c.curOk ? get<uint32_t>(c.curInst) : 0; }
  float GraphTime() override { return call(0, kGraphTime), c.gt[c.gtN++ & 1]; }
  bool GraphA0() override { return c.graph[0xa0] & 1; }
  bool GraphA8() override { return c.graph[0xa8] & 1; }
  bool GraphEvent() override { return call(0, kGraphEvent), c.gev; }
  bool Ready() override { return call(0, kReady), c.ready; }
  float TimeInState() override { return call(0, kTis), c.tis[c.tisN++ & 1]; }
  Vec3 MoverVelocity() override { return call(0, kVel), val(0, 0u), c.vel; }
  bool Lock128() override {
    const uint8_t* l = get<uint8_t*>(c.cache + 0x128);
    return l && get<int32_t>(l + 0x68) != 0;
  }
  bool DriverVf37() override { return call(0, kVf37), c.vf37; }
  bool Jump() override { return call(0, kJump), c.jump; }

  bool Tm1c0() override { return tm(0, 0x1c0); }
  bool TmF8() override { return val(0, 0u), tm(0, 0xf8); }
  bool Tm1f8() override { return tm(0, 0x1f8); }
  bool Tm170() override { return val(0, 0.2f), tm(0, 0x170); }
  bool TmC8() override { return val(0, 0.2f), val(0, 0u), val(0, 0u), tm(0, 0xc8); }
  bool Tm330() override { return val(0, 0u), tm(0, 0x330); }
  bool Tm6f8() override { return val(0, 0x85a6f299u), val(0, 0u), tm(0, 0x6f8); }
  bool Tm700() override { return val(0, 0u), val(0, 0u), val(0, 0u), tm(0, 0x700); }
  bool TmB0(const Vec3& v) override { return put_bytes(0, &v, 12), val(0, 0u), val(0, 0u), tm(0, 0xb0); }
  bool Tm78() override { return tm(0, 0x78); }
  bool Tm260() override { return val(0, 0u), val(0, 1u), tm(0, 0x260); }
  bool Tm270() override { return tm(0, 0x270); }
  bool Tm3e0() override { return val(0, 2u), val(0, 0u), val(0, 0u), tm(0, 0x3e0); }
  bool Tm490() override {
    val(0, uint8_t(1)), val(0, 0u), val(0, 0u), val(0, uint8_t(1)), val(0, uint8_t(0)), val(0, uint8_t(0));
    return tm(0, 0x490);
  }
  bool Tm688() override { return val(0, 0u), val(0, 0u), val(0, 0u), tm(0, 0x688); }
  bool Tm7c0() override { return tm(0, 0x7c0); }
  bool Tm640() override { return tm(0, 0x640); }
  bool Tm6b8() override { return val(0, uint8_t(1)), tm(0, 0x6b8); }
  bool Tm6f0(const StrafeStandData& s) override {
    return logStrafeStand(0, reinterpret_cast<const uint8_t*>(&s)), tm(0, 0x6f0);
  }
  bool Tm6e8() override {
    val(0, 1u), val(0, 0u), val(0, 0u), val(0, uint8_t(0)), val(0, uint8_t(0));
    return tm(0, 0x6e8);
  }
  bool Tm250() override { return tm(0, 0x250); }
  bool Tm68(uint8_t a, uint8_t b, uint32_t anim) override {
    val(0, uint8_t(a)), val(0, 0u), val(0, 0u), val(0, uint8_t(b)), val(0, anim), val(0, uint64_t(0)), val(0, 1.0f);
    for (int i = 0; i < 4; ++i) val(0, uint8_t(0));
    val(0, 0.0f), val(0, uint8_t(0));
    return tm(0, 0x68);
  }
  bool Tm70(uint32_t mode) override {
    val(0, mode), val(0, 0u), val(0, 0u), val(0, uint8_t(0)), val(0, 0xccf0abb4u), val(0, 0xbc424c14u);
    val(0, 0x6c5e4010u), val(0, 0.0f), val(0, uint8_t(0)), val(0, 0u), val(0, 0.0f);
    return tm(0, 0x70);
  }
};

struct PortProc final : JumpLandProcEnv {
  void RunOnEnter(const JumpLandData&) override { call(0, kRunEnter), c.portObj[0x17f] = c.runByte; }
  void RunReset() override { call(0, kRunReset), c.portObj[0x17f] = c.runByte, c.portObj[0x197] = c.runByte; }
  void RunOnExit() override { call(0, kRunExit); }
  uint32_t RunAnim() override { return call(0, kRunAnim), c.runAnim; }
  bool RunVf25(float* out) override { return call(0, kRunVf25), val(0, out != nullptr), c.runVf25; }
  int32_t Mode2a8() override {
    const uint8_t* w = get<uint8_t*>(c.pcache + 0x2a8);
    return w ? get<int32_t>(w + 0x50) : 0;
  }
  bool Flag(uint32_t bit) override { return call(0, kFlag), val(0, bit), c.flag; }
  void SetFlag(uint32_t bit) override { call(0, kSetFlag), val(0, bit); }
  void ClearFlag(uint32_t bit) override { call(0, kClearFlag), val(0, bit); }
  bool Combat() override { return get<void*>(c.pcache + 0xd8) && (call(0, kCombat), c.combat); }
  void RunLandLimits(float* fall, float* speed) override { call(0, kLimits), *fall = c.limFall, *speed = c.limSpeed; }
  void SetGraphVar(uint32_t name, uint32_t v) override { call(0, kGraphVar), val(0, name), val(0, v); }
  bool GraphHas(uint32_t a) override { return call(0, kGraphHas), val(0, a), c.graphHas; }
  void Clear2d8() override {
    if (uint8_t* o = get<uint8_t*>(c.pcache + 0x2d8)) put(o + 0x240, 0u);
  }
};

struct PortEnter final : JumpLandEnterEnv {
  void RunOnEnter(const JumpLandData&) override { call(0, kRunEnter), c.portObj[0x241] = c.runByte; }
  void RunReset() override { call(0, kRunReset), c.portObj[0x243] = c.runByte, c.portObj[0x34f] = c.runByte; }
  int32_t CameraMode() override {
    const uint8_t* cam = get<uint8_t*>(c.cache + 0x108);
    return cam ? get<int32_t>(cam + 0x788) : 0;
  }
  void CameraLandBlend() override { call(0, kCamBlend), val(0, 1.0f); }
  void SubscribeEvents() override {
    for (uint32_t key : {0xba80238u, 0xba80248u}) {
      call(0, kSubscribe);
      val(0, uint64_t(c.base + 0x12e6e70)), val(0, uint64_t(0)), val(0, 0u);
      val(0, c.base ? get<uint64_t>(c.base + key) : 0), val(0, uint64_t(0)), val(0, 0x10101u);
    }
  }
};

struct PortJump final : JumpLandJumpEnv {
  void TmSetA58(uint8_t b) override { call(0, kSetA58), val(0, b); }
  bool Indoors() override { return call(0, kIndoors), c.indoors; }
  bool Tm2a8(uint8_t type, uint32_t flags, const SwingJumpData& d) override {
    call(0, kTm2a8), val(0, type), val(0, flags), val(0, false), logJumpData(0, d), val(0, 0.2f);
    return c.tm2a8;
  }
  void TrackerJumped() override { call(0, kTrkJumped); }
  bool RunJump() override { return call(0, kRunJump), c.runJump; }
};

void randomizeProc(Rng& r) {
  for (auto& b : c.lp) b = uint8_t(r.next());
  put64(c.lp + 0xf0, c.pcache);
  for (auto& b : c.data) b = uint8_t(r.next());
  put(c.data + 0x4c, val(r, 0, 20));
  put(c.data + 0x54, val(r, 0, 15));
  c.data[0x59] = r.chance(50) ? 0 : uint8_t(r.next());
  if (r.chance(50)) put(c.lp + 0x188, 0u);
  c.lp[0x194] = r.chance(50) ? 0 : uint8_t(r.next());
  c.lp[0x197] = r.chance(50) ? 0 : uint8_t(r.next());
  put64(c.pcache + 0x2a8, r.chance(80) ? c.comp2a8 : nullptr);
  put<int32_t>(c.comp2a8 + 0x50, r.chance(80) ? int32_t(r.next() % 4) : int32_t(r.next()));
  put64(c.pcache + 0xa8, c.flags);
  put64(c.flags, c.flagsVt);
  put64(c.pcache + 0xd8, r.chance(70) ? c.d8b : nullptr);
  put64(c.pcache + 0x80, c.owner);
  put64(c.pcache + 0x50, c.pgraph);
  put64(c.pcache + 0x2d8, r.chance(60) ? c.o2d8 : nullptr);
  put(c.o2d8 + 0x240, uint32_t(r.next()));
  c.runByte = uint8_t(r.next()), c.flag = r.chance(30), c.combat = r.chance(30), c.graphHas = r.chance(50);
  c.runVf25 = r.chance(50), c.runAnim = uint32_t(r.next());
  const float fall = get<float>(c.data + 0x4c), speed = get<float>(c.data + 0x54);
  c.limFall = near(r, fall, 2.0f), c.limSpeed = near(r, speed, 2.0f);
}

void randomizeEnter(Rng& r) {
  for (auto& b : c.drv) b = uint8_t(r.next());
  put64(c.drv, c.drvVt);
  put64(c.drv + 0x128, c.cache);
  for (auto& b : c.data) b = uint8_t(r.next());
  c.data[0x58] = r.chance(30) ? 0xc : uint8_t(r.next() % 16);
  c.data[0x59] = r.chance(50) ? 0 : uint8_t(r.next());
  put64(c.cache + 0x108, r.chance(80) ? c.cam : nullptr);
  put<int32_t>(c.cam + 0x788, r.chance(60) ? 8 : int32_t(r.next() % 10));
  c.runByte = uint8_t(r.next());
  // Event.
  put64(c.ev, c.evVt);
  c.evType = r.chance(50) ? 0x2d62526cu : uint32_t(r.next());
  put(c.ev + 0x144, uint32_t(r.next()));
  c.ev[0x138] = r.chance(50) ? 0 : uint8_t(r.next());
  c.drv[0x371] = r.chance(70) ? uint8_t(1 + r.next() % 255) : 0;
  // Jump.
  put64(c.drv + 0x110, c.tm);
  put64(c.cache + 0x250, c.trk);
  c.drv[0x370] = r.chance(50) ? 0 : uint8_t(r.next());
  c.drv[0x373] = r.chance(50) ? 0 : uint8_t(r.next());
  c.indoors = r.chance(30), c.tm2a8 = r.chance(50), c.runJump = r.chance(50);
}

void randomize(Rng& r) {
  for (auto& b : c.drv) b = uint8_t(r.next());
  put64(c.drv, c.drvVt);
  put64(c.drv + 0x10, c.actor);
  put64(c.drv + 0x110, c.tm);
  put64(c.drv + 0x128, c.cache);
  const float t = r.uni(-0.2f, 2.0f);
  c.gt[0] = r.chance(5) ? ext(r) : t;
  c.gt[1] = r.chance(80) ? c.gt[0] : val(r, -0.2f, 2.0f);
  put(c.drv + 0x364, r.chance(50) ? 1e30f : near(r, t, 0.5f));
  put(c.drv + 0x36c, near(r, t, 0.5f));
  put(c.drv + 0x377, uint8_t(r.chance(50)));
  put(c.drv + 0x210, r.chance(50) ? 0u : uint32_t(r.next()));
  put(c.drv + 0x204, near(r, t, 0.5f));
  put(c.drv + 0x368, near(r, t, 0.5f));
  put(c.drv + 0x376, uint8_t(r.chance(50)));
  put(c.drv + 0x1a9, uint8_t(r.chance(50)));
  put64(c.proc, c.procVt);
  put64(c.tm, c.tmVt);
  put64(c.mover, c.moverVt);
  put(c.actor + 0x88, uint16_t(r.chance(50) ? 0 : r.next()));
  put64(c.cache + 0x50, c.graph);
  put64(c.cache + 0xd8, c.d8);
  put64(c.cache + 0xf8, c.mover);
  put64(c.cache + 0x128, r.chance(70) ? c.lock128 : nullptr);
  put<int32_t>(c.lock128 + 0x68, r.chance(60) ? 0 : int32_t(r.next()));
  for (auto& b : c.graph) b = uint8_t(r.next());
  put(c.clipInst + 0x400, val(r, 0, 2));

  const int n = sizeof kSlots / sizeof kSlots[0];
  c.taker = r.chance(25) ? kNoSlot : int(kSlots[r.next() % n]);
  c.jump = r.chance(4), c.vf37 = r.chance(50), c.ready = r.chance(92), c.gev = r.chance(40);
  c.clipOk = r.chance(80), c.curOk = r.chance(85);
  c.procAnim = r.chance(30) ? 0x6c238546u : uint32_t(r.next());
  c.curAnim = r.chance(50) ? c.procAnim : r.chance(30) ? 0x6c238546u : uint32_t(r.next());
  put(c.curInst, c.curAnim);
  c.r1 = val(r, -1, 2), c.r2 = r.chance(30) ? -1.0f : val(r, -1, 2);
  c.tis[0] = near(r, 0.0f, 0.3f), c.tis[1] = r.chance(70) ? c.tis[0] : near(r, 0.15f, 0.1f);
  c.vel = {val(r, -10, 10), val(r, -10, 10), val(r, -10, 10)};
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 300000;
  ts::Checker k{"state_jump_land_oracle"};
  Rng r(1);
  c.base = reinterpret_cast<const uint8_t*>(o.exe.base);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x29bd860, (const void*)&s_comp},       {0x29bea20, (const void*)&s_comp},
      {0x28ce180, (const void*)&s_clipLookup}, {0x28b6720, (const void*)&s_registry},
      {0x3257000, (const void*)&s_range},      {0x28cc150, (const void*)&s_clipRelease},
      {0x28d2480, (const void*)&s_handleGet},  {0x28cc750, (const void*)&s_graphTime},
      {0x28cb8c0, (const void*)&s_graphEvent}, {0x115e000, (const void*)&s_ready},
      {0x3673d70, (const void*)&s_tis},
      {0x12ff7a0, (const void*)&s_runEnterP},  {0x12ff520, (const void*)&s_runReset},
      {0x12ff6f0, (const void*)&s_runExit},    {0x1300280, (const void*)&s_runAnim},
      {0x1300fb0, (const void*)&s_runVf25},    {0x115dd50, (const void*)&s_combat},
      {0x144c000, (const void*)&s_limits},     {0x28ce990, (const void*)&s_graphVar},
      {0x28cd810, (const void*)&s_graphHas},   {0x13027c0, (const void*)&s_runEnterD},
      {0x13022e0, (const void*)&s_runResetD},
      {0xf7dec0, (const void*)&s_camBlend},    {0x29b9ef0, (const void*)&s_subscribe},
      {0x113a4d0, (const void*)&s_setA58},     {0x11389b0, (const void*)&s_indoors},
      {0xf32200, (const void*)&s_trkJumped},   {0x1305920, (const void*)&s_runJump},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  c.drvVt[0x128 / 8] = (const void*)&s_vf37;
  c.drvVt[0x168 / 8] = (const void*)&s_jump;
  c.drvVt[0x1a0 / 8] = c.base + 0x12e69f0;
  c.procVt[0xa8 / 8] = (const void*)&s_procAnim;
  c.moverVt[0x80 / 8] = (const void*)&s_vel;
  c.flagsVt[0x50 / 8] = (const void*)&s_setFlag;
  c.flagsVt[0x58 / 8] = (const void*)&s_clearFlag;
  c.flagsVt[0x60 / 8] = (const void*)&s_flag;
  c.evVt[1] = (const void*)&s_evType;
  const std::pair<uint32_t, const void*> tms[] = {
      {0x1c0, (const void*)&s_tm1c0}, {0xf8, (const void*)&s_tmf8},   {0x1f8, (const void*)&s_tm1f8},
      {0x170, (const void*)&s_tm170}, {0xc8, (const void*)&s_tmc8},   {0x330, (const void*)&s_tm330},
      {0x6f8, (const void*)&s_tm6f8}, {0x700, (const void*)&s_tm700}, {0xb0, (const void*)&s_tmb0},
      {0x78, (const void*)&s_tm78},   {0x260, (const void*)&s_tm260}, {0x270, (const void*)&s_tm270},
      {0x3e0, (const void*)&s_tm3e0}, {0x490, (const void*)&s_tm490}, {0x688, (const void*)&s_tm688},
      {0x7c0, (const void*)&s_tm7c0}, {0x640, (const void*)&s_tm640}, {0x6b8, (const void*)&s_tm6b8},
      {0x6f0, (const void*)&s_tm6f0}, {0x6e8, (const void*)&s_tm6e8}, {0x250, (const void*)&s_tm250},
      {0x68, (const void*)&s_tm68},   {0x70, (const void*)&s_tm70},
  };
  for (auto [off, fn] : tms) c.tmVt[off / 8] = fn;
  c.tmVt[0x2a8 / 8] = (const void*)&s_tm2a8;

  auto o_check = o.fn<MSABI bool (*)(void*)>(0x12e61d0);
  static Port port;
  int n_true = 0;
  for (int i = 0; i < n; ++i) {
    randomize(r);
    alignas(16) uint8_t drv[sizeof c.drv];
    std::memcpy(drv, c.drv, sizeof drv);
    for (auto& l : c.log) l.clear();
    c.gtN = c.tisN = 0;
    const bool want = o_check(c.drv);
    c.gtN = c.tisN = 0;
    const bool got = JumpLandCheckTransitions(*reinterpret_cast<JumpLandDriver*>(drv), port);
    k.eq_u32(got, want, "0x12e61d0 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x12e61d0 calls", i);
    k.eq_bytes({drv, sizeof drv}, {c.drv, sizeof c.drv}, "0x12e61d0 driver", i);
    n_true += want;
  }
  // Processor overrides and the driver's OnEnter / event handler.
  auto o_penter = o.fn<MSABI void (*)(void*, void*)>(0x12e5cf0);
  auto o_preset = o.fn<MSABI void (*)(void*)>(0x12e5cb0);
  auto o_pexit = o.fn<MSABI void (*)(void*)>(0x12e5e80);
  auto o_panim = o.fn<MSABI uint32_t (*)(void*)>(0x12e5ef0);
  auto o_pvf25 = o.fn<MSABI bool (*)(void*, float*)>(0x12e5ec0);
  auto o_denter = o.fn<MSABI void (*)(void*, void*)>(0x12e6080);
  auto o_event = o.fn<MSABI void (*)(void*, void*)>(0x12e6e70);
  auto o_jump = o.fn<MSABI bool (*)(void*)>(0x12e6910);
  auto o_dreset = o.fn<MSABI void (*)(void*)>(0x12e6010);
  auto o_vf51 = o.fn<MSABI void (*)(void*)>(0x12e6a70);
  static PortJump pj;
  static PortProc pp;
  static PortEnter pe;
  int n_soft = 0, n_anim = 0, n_cam = 0;
  for (int i = 0; i < n; ++i) {
    const char* names[] = {"0x12e5cf0", "0x12e5cb0", "0x12e5e80", "0x12e5ef0", "0x12e5ec0"};
    for (int f = 0; f < 5; ++f) {
      randomizeProc(r);
      alignas(16) uint8_t lp0[sizeof c.lp], o2d80[sizeof c.o2d8];
      std::memcpy(lp0, c.lp, sizeof lp0);
      std::memcpy(o2d80, c.o2d8, sizeof o2d80);
      for (auto& l : c.log) l.clear();
      float outW = -7.0f, outG = -7.0f;
      const bool withOut = r.chance(70);
      uint32_t want = 0, got = 0;
      if (f == 0) o_penter(c.lp, c.data);
      if (f == 1) o_preset(c.lp);
      if (f == 2) o_pexit(c.lp);
      if (f == 3) want = o_panim(c.lp);
      if (f == 4) want = o_pvf25(c.lp, withOut ? &outW : nullptr);
      alignas(16) uint8_t lpW[sizeof c.lp], o2d8W[sizeof c.o2d8];
      std::memcpy(lpW, c.lp, sizeof lpW);
      std::memcpy(o2d8W, c.o2d8, sizeof o2d8W);
      std::memcpy(c.lp, lp0, sizeof lp0);
      std::memcpy(c.o2d8, o2d80, sizeof o2d80);
      c.portObj = c.lp;
      auto& p = *reinterpret_cast<JumpLandProc*>(c.lp);
      if (f == 0) JumpLandProcOnEnter(p, *reinterpret_cast<const JumpLandData*>(c.data), pp);
      if (f == 1) JumpLandProcReset(p, pp);
      if (f == 2) JumpLandProcOnExit(pp);
      if (f == 3) got = JumpLandProcAnim(p, pp);
      if (f == 4) got = JumpLandProcVf25(withOut ? &outG : nullptr, pp);
      char what[64];
      std::snprintf(what, sizeof what, "%s result", names[f]);
      k.eq_u32(got, want, what, i);
      std::snprintf(what, sizeof what, "%s out", names[f]);
      k.eq_u32(std::bit_cast<uint32_t>(outG), std::bit_cast<uint32_t>(outW), what, i);
      std::snprintf(what, sizeof what, "%s calls", names[f]);
      k.eq_bytes(c.log[0], c.log[1], what, i);
      std::snprintf(what, sizeof what, "%s processor", names[f]);
      k.eq_bytes({c.lp, sizeof c.lp}, {lpW, sizeof lpW}, what, i);
      std::snprintf(what, sizeof what, "%s +0x2d8", names[f]);
      k.eq_bytes({c.o2d8, sizeof c.o2d8}, {o2d8W, sizeof o2d8W}, what, i);
      if (f == 0) n_soft += c.lp[0x198];
      if (f == 3) n_anim += got != get<uint32_t>(lp0 + 0x188);
    }

    randomizeEnter(r);
    alignas(16) uint8_t d0[sizeof c.drv];
    std::memcpy(d0, c.drv, sizeof d0);
    for (auto& l : c.log) l.clear();
    o_denter(c.drv, c.data);
    alignas(16) uint8_t dW[sizeof c.drv];
    std::memcpy(dW, c.drv, sizeof dW);
    std::memcpy(c.drv, d0, sizeof d0);
    c.portObj = c.drv;
    JumpLandDriverOnEnter(*reinterpret_cast<JumpLandDriver*>(c.drv), *reinterpret_cast<const JumpLandData*>(c.data),
                          pe);
    k.eq_bytes(c.log[0], c.log[1], "0x12e6080 calls", i);
    k.eq_bytes({c.drv, sizeof c.drv}, {dW, sizeof dW}, "0x12e6080 driver", i);
    n_cam += c.drv[0x374] != d0[0x374];
    std::memcpy(c.drv, d0, sizeof d0);
    o_event(c.drv, c.ev);
    std::memcpy(dW, c.drv, sizeof dW);
    std::memcpy(c.drv, d0, sizeof d0);
    JumpLandEvent(*reinterpret_cast<JumpLandDriver*>(c.drv), c.evType, get<uint32_t>(c.ev + 0x144), c.ev[0x138]);
    k.eq_bytes({c.drv, sizeof c.drv}, {dW, sizeof dW}, "0x12e6e70 driver", i);

    std::memcpy(c.drv, d0, sizeof d0);
    for (auto& l : c.log) l.clear();
    o_dreset(c.drv);
    std::memcpy(dW, c.drv, sizeof dW);
    std::memcpy(c.drv, d0, sizeof d0);
    JumpLandDriverReset(*reinterpret_cast<JumpLandDriver*>(c.drv), pe);
    k.eq_bytes(c.log[0], c.log[1], "0x12e6010 calls", i);
    k.eq_bytes({c.drv, sizeof c.drv}, {dW, sizeof dW}, "0x12e6010 driver", i);
    std::memcpy(c.drv, d0, sizeof d0);
    o_vf51(c.drv);
    std::memcpy(dW, c.drv, sizeof dW);
    std::memcpy(c.drv, d0, sizeof d0);
    JumpLandVf51(*reinterpret_cast<JumpLandDriver*>(c.drv));
    k.eq_bytes({c.drv, sizeof c.drv}, {dW, sizeof dW}, "0x12e6a70 driver", i);

    std::memcpy(c.drv, d0, sizeof d0);
    for (auto& l : c.log) l.clear();
    const bool wantJ = o_jump(c.drv);
    const bool gotJ = JumpLandJump(*reinterpret_cast<const JumpLandDriver*>(c.drv), pj);
    k.eq_u32(gotJ, wantJ, "0x12e6910 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x12e6910 calls", i);
  }
  std::fprintf(stderr, "processor: %d soft landings, %d anims chosen; driver: %d camera land blends, %d event jumps\n",
               n_soft, n_anim, n_cam, c.cnt[kTrkJumped]);
  std::fprintf(stderr, "%d cases, %d true; original's calls: %d clip lookups, %d ranges, %d mover velocities, %d jumps\n",
               n, n_true, c.cnt[kClipLookup], c.cnt[kRange], c.cnt[kVel], c.cnt[kJump]);
  std::fprintf(stderr, "TM slots taken:");
  for (uint32_t s : kSlots) std::fprintf(stderr, " %x:%d", s, c.took[s / 8]);
  std::fprintf(stderr, "\n");
  return k.report();
}
