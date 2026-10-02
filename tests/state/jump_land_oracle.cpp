// Oracle test of HeroStateJumpLandLocal's transitions (port/state/jump_land.cpp): vf12 0x12e61d0 with the driver's
// own vf52 0x12e69f0 and 0x1134ec0 real, on random driver bytes and callee answers. Every other callee is a
// logging stub: the processor component and its anim, the clip lookup, ranges and release, the graph's handle,
// time and event, 0x115e000, the time in state, the mover velocity, driver vf37 and vf45, and the 24
// HeroTransitionManager slots with their arguments. Compares the result, the call logs and the driver bytes.
// Needs the game files. Usage: state_jump_land_oracle <recordings dir> <test set file> [cases]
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
  kCount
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
  alignas(16) uint8_t drv[0x378] = {}, proc[0x10] = {}, actor[0x100] = {}, tm[0x10] = {}, cache[0x140] = {},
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
  bool Tm68(bool a, bool b, uint32_t anim) override {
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
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  c.drvVt[0x128 / 8] = (const void*)&s_vf37;
  c.drvVt[0x168 / 8] = (const void*)&s_jump;
  c.drvVt[0x1a0 / 8] = c.base + 0x12e69f0;
  c.procVt[0xa8 / 8] = (const void*)&s_procAnim;
  c.moverVt[0x80 / 8] = (const void*)&s_vel;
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
  std::fprintf(stderr, "%d cases, %d true; original's calls: %d clip lookups, %d ranges, %d mover velocities, %d jumps\n",
               n, n_true, c.cnt[kClipLookup], c.cnt[kRange], c.cnt[kVel], c.cnt[kJump]);
  std::fprintf(stderr, "TM slots taken:");
  for (uint32_t s : kSlots) std::fprintf(stderr, " %x:%d", s, c.took[s / 8]);
  std::fprintf(stderr, "\n");
  return k.report();
}
