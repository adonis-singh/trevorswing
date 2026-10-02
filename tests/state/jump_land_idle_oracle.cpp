// Oracle test of HeroStateJumpLandIdle (port/state/jump_land_idle.cpp) on random object bytes and callee answers.
// Driver: transitions vf12 0x1366330 with its helper 0x1366a50 and 0x14563b0 real; every other callee is a logging
// stub (the graph's clip, its ranges, time and event, the window reset (it rewrites the window bytes), the time in
// state, the lock release, 0x3471260, the +0x2d8 component, the tracker mode, the anim transition, driver vf20 and
// the HeroTransitionManager slots with their arguments). Compares the result, the call logs and the driver bytes.
// Needs the game files. Usage: state_jump_land_idle_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_jump_land_idle.h"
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
  kRange, kWindowReset, kGraphTime, kGraphEvent, kTis, kLock60, kActor, kEnd2d8, kTrkMode, kAnimTrans, kVf20, kTm,
  kCount
};

constexpr uint32_t kSlots[] = {0x398, 0x6f8, 0x700, 0xb0, 0x7c0, 0x728, 0x2a8, 0x70, 0x68};
constexpr int kNoSlot = 0x7fff;
constexpr uint32_t kCurH = 0x6160;

struct Ctx {
  std::vector<uint8_t> log[2];
  int cnt[kCount] = {};
  int took[0x800 / 8] = {};
  // Answers.
  int taker;
  bool curOk, gev, actor, animTrans, vf20;
  int32_t trkMode;
  float r1, r2, gt, tis[2];
  int tisN;
  uint8_t window[0x20];  // what the window reset writes to +0x180..+0x1a0
  uint8_t* portDrv;
  const void* drvVt[0x20] = {};
  const void* tmVt[0x100] = {};
  const void* lockVt[0x10] = {};
  alignas(16) uint8_t drv[0x1c8] = {}, actorObj[0x10] = {}, tm[0x10] = {}, cache[0x2e0] = {}, graph[0x100] = {},
                      lock60[0x10] = {}, o2d8[0x10] = {}, trk[0x10] = {}, curInst[0x3d0] = {};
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
void logRequest(int who, const uint8_t* q) {
  uint8_t b[0x26];
  std::memcpy(b, q, sizeof b);
  std::memset(b + 0x10, 0, 4);
  b[0x25] &= 1;
  put_bytes(who, b, sizeof b);
}

// ---- the original's callees ----
MSABI void* s_handleGet(uint8_t* at, uint32_t* h, uint64_t) {
  need(at == c.graph + 0x70);
  *h = kCurH;
  return h;
}
MSABI void* s_registry(void*, uint32_t h) { return need(h == kCurH), c.curOk ? c.curInst : nullptr; }
MSABI float s_range(void* actor, void* inst, uint32_t key) {
  need(actor == c.actorObj && inst == c.curInst);
  call(1, kRange), val(1, key);
  return key == 0x4e54fa8f ? c.r1 : c.r2;
}
MSABI void s_windowReset(void* actor, uint8_t* w, uint32_t z) {
  need(actor == c.actorObj && w == c.drv + 0x180 && z == 0);
  call(1, kWindowReset);
  std::memcpy(w, c.window, sizeof c.window);
}
MSABI float s_graphTime(void* g, uint64_t z) {
  need(g == c.graph && uint32_t(z) == 0);
  return call(1, kGraphTime), c.gt;
}
MSABI bool s_graphEvent(void* g, uint64_t z) {
  need(g == c.graph && uint32_t(z) == 0);
  return call(1, kGraphEvent), c.gev;
}
MSABI float s_tis(void* d) { return need(d == c.drv), call(1, kTis), c.tis[c.tisN++ & 1]; }
MSABI void s_lock60(void* l, uint32_t a, uint32_t b) { need(l == c.lock60), call(1, kLock60), val(1, a), val(1, b); }
MSABI bool s_actor(void* a) { return need(a == c.actorObj), call(1, kActor), c.actor; }
MSABI void s_end2d8(void* o) { need(o == c.o2d8), call(1, kEnd2d8); }
MSABI int32_t s_trkMode(void* t) { return need(t == c.trk), call(1, kTrkMode), c.trkMode; }
MSABI bool s_animTrans(void* d, uint8_t* w, int32_t k, const uint8_t* q) {
  need(d == c.drv && w == c.drv + 0x180);
  call(1, kAnimTrans), val(1, k), logRequest(1, q);
  return c.animTrans;
}
MSABI bool s_vf20(void* d) { return need(d == c.drv), call(1, kVf20), c.vf20; }

MSABI bool s_tm398(void* t, uint32_t a, uint32_t b, uint8_t d) {
  return need(t == c.tm), val(1, a), val(1, b), val(1, d), tm(1, 0x398);
}
MSABI bool s_tm6f8(void* t, uint32_t a, uint32_t b) { return need(t == c.tm), val(1, a), val(1, b), tm(1, 0x6f8); }
MSABI bool s_tm700(void* t, uint32_t a, uint32_t b, uint32_t d) {
  return need(t == c.tm), val(1, a), val(1, b), val(1, d), tm(1, 0x700);
}
MSABI bool s_tmb0(void* t, const float* v, uint32_t a, uint32_t b) {
  need(t == c.tm);
  put_bytes(1, v, 12), val(1, a), val(1, b);
  return tm(1, 0xb0);
}
MSABI bool s_tm7c0(void* t) { return need(t == c.tm), tm(1, 0x7c0); }
MSABI bool s_tm728(void* t) { return need(t == c.tm), tm(1, 0x728); }
MSABI bool s_tm2a8(void* t, uint8_t type, uint32_t flags, const void* dir, const void* data, float w) {
  need(t == c.tm);
  val(1, type), val(1, flags), val(1, dir != nullptr), val(1, data != nullptr), val(1, w);
  return tm(1, 0x2a8);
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
struct Port final : JumpLandIdleCheckEnv {
  bool CurrentClip(uint32_t* id) override {
    if (!c.curOk) return false;
    *id = get<uint32_t>(c.curInst + 0x3c8);
    return true;
  }
  float ClipRange(uint32_t key) override { return call(0, kRange), val(0, key), key == 0x4e54fa8f ? c.r1 : c.r2; }
  void WindowReset() override { call(0, kWindowReset), std::memcpy(c.portDrv + 0x180, c.window, sizeof c.window); }
  float GraphTime() override { return call(0, kGraphTime), c.gt; }
  bool GraphA0() override { return c.graph[0xa0] & 1; }
  bool GraphA8() override { return c.graph[0xa8] & 1; }
  bool GraphEvent() override { return call(0, kGraphEvent), c.gev; }
  float TimeInState() override { return call(0, kTis), c.tis[c.tisN++ & 1]; }
  void Lock60Release() override {
    if (get<void*>(c.cache + 0x60)) call(0, kLock60), val(0, 0u), val(0, 2u);
  }
  bool Actor3471260() override { return call(0, kActor), c.actor; }
  bool End2d8() override {
    if (!get<void*>(c.cache + 0x2d8)) return false;
    return call(0, kEnd2d8), true;
  }
  int32_t TrackerMode() override { return call(0, kTrkMode), c.trkMode; }
  bool AnimTransition(const AnimTransitionRequest& q) override {
    call(0, kAnimTrans), val(0, -1), logRequest(0, reinterpret_cast<const uint8_t*>(&q));
    return c.animTrans;
  }
  bool DriverVf20() override { return call(0, kVf20), c.vf20; }

  bool Tm398() override { return val(0, 0u), val(0, 1u), val(0, uint8_t(1)), tm(0, 0x398); }
  bool Tm6f8() override { return val(0, 0x85a6f299u), val(0, 0u), tm(0, 0x6f8); }
  bool Tm700() override { return val(0, 0u), val(0, 0u), val(0, 0u), tm(0, 0x700); }
  bool TmB0(const Vec3& v) override { return put_bytes(0, &v, 12), val(0, 0u), val(0, 0u), tm(0, 0xb0); }
  bool Tm7c0() override { return tm(0, 0x7c0); }
  bool Tm728() override { return tm(0, 0x728); }
  bool Tm2a8() override {
    val(0, uint8_t(3)), val(0, 0x22u), val(0, false), val(0, false), val(0, 0.2f);
    return tm(0, 0x2a8);
  }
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
  put64(c.drv + 0x10, c.actorObj);
  put64(c.drv + 0x110, c.tm);
  put64(c.drv + 0x128, c.cache);
  const float t = r.uni(-0.2f, 2.0f);
  c.gt = r.chance(5) ? ext(r) : t;
  put(c.drv + 0x19c, r.chance(30) ? -1.0f : near(r, t, 0.5f));
  put(c.drv + 0x1b8, near(r, t, 0.5f));
  put(c.drv + 0x1bc, near(r, t, 0.5f));
  const uint32_t clip = uint32_t(r.next());
  put(c.curInst + 0x3c8, clip);
  put(c.drv + 0x1b0, r.chance(30) ? clip : uint32_t(r.next()));
  c.drv[0x1c0] = r.chance(40) ? 0 : uint8_t(r.next());
  c.drv[0x1c1] = r.chance(70) ? 0 : uint8_t(r.next());
  c.drv[0x1c3] = r.chance(50) ? 0 : uint8_t(r.next());
  put64(c.tm, c.tmVt);
  put64(c.lock60, c.lockVt);
  put64(c.cache + 0x50, c.graph);
  put64(c.cache + 0x60, r.chance(80) ? c.lock60 : nullptr);
  put64(c.cache + 0x250, c.trk);
  put64(c.cache + 0x2d8, r.chance(60) ? c.o2d8 : nullptr);
  for (auto& b : c.graph) b = uint8_t(r.next());
  for (auto& b : c.window) b = uint8_t(r.next());
  put(c.window + 0x1c, r.chance(50) ? -1.0f : near(r, t, 0.5f));

  const int n = sizeof kSlots / sizeof kSlots[0];
  c.taker = r.chance(25) ? kNoSlot : int(kSlots[r.next() % n]);
  c.curOk = r.chance(85), c.gev = r.chance(40), c.actor = r.chance(60), c.animTrans = r.chance(8);
  c.vf20 = r.chance(10), c.trkMode = r.chance(50) ? 1 : int32_t(r.next() % 6);
  c.r1 = r.chance(30) ? -1.0f : val(r, -1, 2), c.r2 = r.chance(30) ? -1.0f : val(r, -1, 2);
  c.tis[0] = near(r, 0.1f, 0.2f), c.tis[1] = r.chance(70) ? c.tis[0] : near(r, 0.1f, 0.2f);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 300000;
  ts::Checker k{"state_jump_land_idle_oracle"};
  Rng r(1);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x28d2480, (const void*)&s_handleGet}, {0x28b6720, (const void*)&s_registry},
      {0x3257000, (const void*)&s_range},     {0x14563e0, (const void*)&s_windowReset},
      {0x28cc750, (const void*)&s_graphTime}, {0x28cb8c0, (const void*)&s_graphEvent},
      {0x3673d70, (const void*)&s_tis},       {0x3471260, (const void*)&s_actor},
      {0xf20c50, (const void*)&s_end2d8},     {0xf30370, (const void*)&s_trkMode},
      {0x11a0420, (const void*)&s_animTrans},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  c.drvVt[0xa0 / 8] = (const void*)&s_vf20;
  c.lockVt[0x58 / 8] = (const void*)&s_lock60;
  const std::pair<uint32_t, const void*> tms[] = {
      {0x398, (const void*)&s_tm398}, {0x6f8, (const void*)&s_tm6f8}, {0x700, (const void*)&s_tm700},
      {0xb0, (const void*)&s_tmb0},   {0x7c0, (const void*)&s_tm7c0}, {0x728, (const void*)&s_tm728},
      {0x2a8, (const void*)&s_tm2a8}, {0x70, (const void*)&s_tm70},   {0x68, (const void*)&s_tm68},
  };
  for (auto [off, fn] : tms) c.tmVt[off / 8] = fn;

  auto o_check = o.fn<MSABI bool (*)(void*)>(0x1366330);
  static Port port;
  int n_true = 0;
  for (int i = 0; i < n; ++i) {
    randomize(r);
    alignas(16) uint8_t drv[sizeof c.drv];
    std::memcpy(drv, c.drv, sizeof drv);
    for (auto& l : c.log) l.clear();
    c.tisN = 0;
    const bool want = o_check(c.drv);
    c.tisN = 0;
    c.portDrv = drv;
    const bool got = JumpLandIdleCheckTransitions(*reinterpret_cast<JumpLandIdleDriver*>(drv), port);
    k.eq_u32(got, want, "0x1366330 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1366330 calls", i);
    k.eq_bytes({drv, sizeof drv}, {c.drv, sizeof c.drv}, "0x1366330 driver", i);
    n_true += want;
  }
  std::fprintf(stderr, "%d cases, %d true; original's calls: %d ranges, %d window resets, %d anim transitions, %d vf20\n",
               n, n_true, c.cnt[kRange], c.cnt[kWindowReset], c.cnt[kAnimTrans], c.cnt[kVf20]);
  std::fprintf(stderr, "TM slots taken:");
  for (uint32_t s : kSlots) std::fprintf(stderr, " %x:%d", s, c.took[s / 8]);
  std::fprintf(stderr, "\n");
  return k.report();
}
