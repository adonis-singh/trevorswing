// Oracle test of port/timescale/timescale.cpp: TimeScaleSystem's request 0x2db0130, set 0x2db0190 and per-frame resolve 0x2dafaf0 (with the
// bitmask 0x2dafa60 and MoveTowards 0x3113c10 real), and the TimeScaleRamped component's update 0x2dade10 (with the clock step 0x2dae6a0 real)
// and release 0x2dada40, from Spider-Man2.exe on random system / component images beside the port. Compared: the whole system image (0x988
// bytes), the component image (0x90), the double 0xc10e6a0, the posted events' fields, and the ordered log of engine calls with their arguments.
// Real: the exe's powf (ucrtbase), strlen / memcpy of the name copy. Stubbed (logged): the owner lookup 0x29bd7b0 and handle 0x29ba730, the event
// post 0x2a3eea0 / name copy 0x2fb94e0, the profiler 0x2d53120, the audio smoothing 0x2bfb920, 0x2daf100, the callbacks at +0x978 / +0x980, the
// component's disable 0x29ba570, the blend-out event's builder (0x2fb75a0 ...) and post 0x29ba890, the units-2 actor lookups.
// Usage: timescale_oracle <recordings dir> <test set file> [cases]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/timescale.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::timescale;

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
  bool chance(int pct) { return int(next() % 100) < pct; }
  float uni(float a, float b) { return a + (b - a) * float(double(next() >> 40) * 0x1p-24); }
  // A float with the edge values the code branches on.
  float f(float scale, std::initializer_list<float> edges = {}) {
    const uint64_t k = next() % 40;
    if (k < 2) return 0.0f;
    if (k == 2) return -0.0f;
    if (k == 3) return __builtin_bit_cast(float, 0x7fc00000u);
    if (k == 4) return __builtin_bit_cast(float, 0xffc00000u | uint32_t(next() & 0x3fffff));
    if (k == 5) return chance(50) ? INFINITY : -INFINITY;
    if (k < 20 && edges.size()) {
      const float e = edges.begin()[next() % edges.size()];
      const int d = int(next() % 3) - 1;
      return d == 0 ? e : std::nextafter(e, d > 0 ? INFINITY : -INFINITY);
    }
    return uni(-scale, scale);
  }
  double d(double scale) {
    const uint64_t k = next() % 20;
    if (k < 3) return 0.0;
    if (k == 3) return __builtin_bit_cast(double, 0x7ff8000000000000ull);
    if (k == 4) return -1.0;
    return double(uni(-float(scale), float(scale)));
  }
};

template <class T> void put(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
template <class T> T get(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}

struct Log {
  uint32_t id;
  uint64_t a, b, c;
  bool operator==(const Log& o) const { return id == o.id && a == o.a && b == o.b && c == o.c; }
};
std::vector<Log> g_exeLog, g_portLog;
std::vector<Log>* g_log = &g_exeLog;
enum : uint32_t { kLOwner, kLPost, kLName, kLChange, kLSmooth, kLClear, kLFirst, kLLast, kLActor, kLScale, kLBlendOut, kLDisable };
void L(uint32_t id, uint64_t a = 0, uint64_t b = 0, uint64_t c = 0) { g_log->push_back({id, a, b, c}); }

uint8_t* g_sys;  // the exe's global system object (.data 0x9f97420)
alignas(16) uint8_t g_ev[8][0x200], g_evP[8][0x200];
size_t g_exeEvents = 0, g_portEvents = 0;
alignas(16) float g_table[64];
alignas(16) uint8_t g_actorObj[0x200], g_compObj[0x200];
alignas(16) uint8_t g_tableHolder[0x40];
uint32_t g_ownerHandle = 0;
struct World {
  bool owner, hasActor, hasComp;
  float actorScale;
} W;

// ---- the exe's callees, stubbed ---------------------------------------------------------------------------------------------
MSABI void* s_owner(void*) {
  L(kLOwner);
  return W.owner ? reinterpret_cast<void*>(0x1000) : nullptr;
}
MSABI uint32_t* s_handle(void*, uint32_t*) { return &g_ownerHandle; }
MSABI uint8_t* s_post(void*, uint32_t hash, uint32_t sender) {
  L(kLPost, hash, sender);
  std::memset(g_ev[g_exeEvents & 7], 0, 0x200);
  return g_ev[g_exeEvents++ & 7];
}
MSABI void s_name(void*, const uint8_t* name) { L(kLName, uint64_t((name - g_sys - System::kName) / 0x18)); }
MSABI void s_change(uint32_t, float v) { L(kLChange, __builtin_bit_cast(uint32_t, v)); }
MSABI void s_smooth(void*, float v, void*) { L(kLSmooth, __builtin_bit_cast(uint32_t, v)); }
MSABI void s_clear(void*, float) { L(kLClear); }
MSABI void s_first() { L(kLFirst); }
MSABI void s_last() { L(kLLast); }
// Units 2: the actor's handle -> actor -> component -> scale.
MSABI void* s_actor(const uint32_t* h) {
  L(kLActor, *h);
  return W.hasActor ? g_actorObj : nullptr;  // [+0x88] random: 0 takes the 0x29bea20 lookup, else 0x29bd860
}
MSABI void* s_find(void*, const void*) { return W.hasComp ? g_compObj : nullptr; }
MSABI float s_scale(void*, int) {
  L(kLScale);
  return W.actorScale;
}
// The blend-out event: built on the stack (0x2fb75a0 ..., both stubbed), posted by 0x29ba890(comp, event, handle).
MSABI void s_ignore() {}
MSABI void s_postEvent(void*, const uint8_t* ev, uint32_t) { L(kLBlendOut, get<uint32_t>(ev, 0x138), get<uint32_t>(ev, 0x13c)); }
MSABI void s_disable(void*, int) { L(kLDisable); }
// The CRT's memcpy / strncpy import behind 0x30822a0's name copy (Wine's calls an unresolved kernel32 function in this loader): 0x14506fbf9(dest, src, n).
MSABI void* s_copy(void* d, const void* src, size_t n) { return std::memmove(d, src, n); }

// ---- the port's environments ------------------------------------------------------------------------------------------------
struct PortSys : SystemEnv {
  double dt = 0;
  double out = 0;
  double RealDt() override { return dt; }
  void SetGlobalDouble(double v) override { out = v; }
  void CallFirstSlow(System&) override { L(kLFirst); }
  void CallLastRestore(System&) override { L(kLLast); }
  bool HasOwner() override {
    L(kLOwner);
    return W.owner;
  }
  float ChannelTable(int c) override { return g_table[c]; }
  void PostEvent(uint32_t hash, int channel) override {
    L(kLPost, hash, g_ownerHandle);
    uint8_t* e = g_evP[g_portEvents++ & 7];
    std::memset(e, 0, 0x200);
    put<float>(e, 0x138, ChannelTable(channel));
    put<uint64_t>(e, 8, get<uint64_t>(e, 8) | 0x200);
    put<uint64_t>(e, 0x18, get<uint64_t>(e, 0x18) | 0x200);
  }
  void PostSystemStart(int active) override {
    L(kLPost, kEventSystemStart, g_ownerHandle);
    std::memset(g_evP[g_portEvents++ & 7], 0, 0x200);
    L(kLName, uint64_t(active));
  }
  void PostSystemStop() override {
    L(kLPost, kEventSystemStop, g_ownerHandle);
    std::memset(g_evP[g_portEvents++ & 7], 0, 0x200);
  }
  void PostSlowEntered() override {
    L(kLPost, kEventSlowEntered, g_ownerHandle);
    std::memset(g_evP[g_portEvents++ & 7], 0, 0x200);
  }
  void LogChange(float v) override { L(kLChange, __builtin_bit_cast(uint32_t, v)); }
  void Smoothed(float v, System&) override { L(kLSmooth, __builtin_bit_cast(uint32_t, v)); }
  void ClearSlowed(System&) override { L(kLClear); }
};
struct PortRamped : RampedEnv {
  double dt = 0;
  double RealDt() override { return dt; }
  bool ActorScale(uint32_t h, float* s) override {
    L(kLActor, h);
    if (!W.hasActor || !W.hasComp) return false;
    L(kLScale);
    *s = W.actorScale;
    return true;
  }
  float ChannelTable(int c) override { return g_table[c]; }
  void PostBlendOut(float t, float b) override { L(kLBlendOut, __builtin_bit_cast(uint32_t, t), __builtin_bit_cast(uint32_t, b)); }
  void Disable() override { L(kLDisable); }
};

const char* const kNames[] = {"", "TimeScale", "Dodge", "a very long channel name that is over 23 chars", "0123456789abcdefghijklm", "0123456789abcdefghijkl"};
const char* PickName(Rng& r) { return r.chance(15) ? nullptr : kNames[r.next() % 6]; }

float RandScale(Rng& r) {
  if (r.chance(20)) return FloatFromBits(kNoRequestBits);
  if (r.chance(25)) return 1.0f;
  return r.f(1.5f, {1.0f, 0.2f, 0.0f});
}

// Exponents of powf(w, e) with w in [0, 1]: a negative one at w = 0 is a pole error whose CRT handler calls a kernel32 function this loader lacks.
float PosExp(Rng& r) {
  if (r.chance(3)) return __builtin_bit_cast(float, 0x7fc00000u);
  return r.chance(15) ? (r.chance(50) ? 0.0f : 1.0f) : r.uni(0.0f, 3.0f);
}

void RandomSystem(Rng& r, uint8_t* b) {
  std::memset(b, 0, 0x988);
  put<uint32_t>(b, System::kOwner, uint32_t(r.next()));
  put<float>(b, System::kGlobal, r.chance(40) ? 1.0f : r.f(1.5f, {1.0f, 0.0f}));
  put<float>(b, System::kSmoothed, r.f(1.5f, {1.0f, 0.0f}));
  for (int c = 0; c < kChannels; c++) {
    put<float>(b, System::kScale + 4 * c, r.chance(55) ? 1.0f : r.f(1.5f, {1.0f, 0.2f}));
    put<float>(b, System::kPrevScale + 4 * c, r.chance(55) ? 1.0f : r.f(1.5f, {1.0f, 0.2f}));
    put<float>(b, System::kRate + 4 * c, r.chance(50) ? 30.0f : r.f(60.0f, {30.0f, 0.0f}));
    put<int32_t>(b, System::kType + 4 * c, r.chance(50) ? 0 : int32_t(r.next() % 5));
    put<int32_t>(b, System::kDefaultType + 4 * c, int32_t(r.next() % 5));
    put<int32_t>(b, System::kPriority + 4 * c, r.chance(40) ? 0 : int32_t(r.next() % 7) - 3);
    b[System::kEnabled + c] = r.chance(75);
    for (int i = 0; i < 0x18; i++) b[System::kName + 0x18 * c + i] = uint8_t(r.next());
    uint8_t* q = b + System::kRequests + 0x24 * c;
    put<uint32_t>(q, 0, uint32_t(r.next()));
    put<float>(q, 4, FloatFromBits(kNoRequestBits));
    put<int32_t>(q, 8, r.chance(50) ? 0 : int32_t(r.next() % 5));
    const char* n = PickName(r);
    std::memset(q + 0xc, 0, 0x18);
    if (n) std::memcpy(q + 0xc, n, std::min<size_t>(std::strlen(n), 0x17));
  }
  put<int32_t>(b, System::kActive, int32_t(r.next() % kChannels));
  b[System::kSlowed] = r.chance(40);
  put<uint32_t>(b, System::kMask, r.chance(40) ? 0u : (r.chance(50) ? 1u << (r.next() % kChannels) : uint32_t(r.next()) & 0xfffffff));
  b[System::kFlags] = uint8_t(r.next());
  put<uint64_t>(b, System::kFirstSlow, r.chance(60) ? reinterpret_cast<uint64_t>(&s_first) : 0);
  put<uint64_t>(b, System::kLastRestore, r.chance(60) ? reinterpret_cast<uint64_t>(&s_last) : 0);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"timescale_oracle"};
  Rng r(23);
  const auto& e = o.exe;
  g_sys = reinterpret_cast<uint8_t*>(e.base + 0x9f97420);
  e.patch_jump(0x29bd7b0, reinterpret_cast<const void*>(&s_owner));
  e.patch_jump(0x29ba730, reinterpret_cast<const void*>(&s_handle));
  e.patch_jump(0x2a3eea0, reinterpret_cast<const void*>(&s_post));
  e.patch_jump(0x2fb94e0, reinterpret_cast<const void*>(&s_name));
  e.patch_jump(0x2d53120, reinterpret_cast<const void*>(&s_change));
  e.patch_jump(0x2bfb920, reinterpret_cast<const void*>(&s_smooth));
  e.patch_jump(0x2daf100, reinterpret_cast<const void*>(&s_clear));
  e.patch_jump(0x28a8970, reinterpret_cast<const void*>(&s_actor));
  e.patch_jump(0x29bd860, reinterpret_cast<const void*>(&s_find));
  e.patch_jump(0x29bea20, reinterpret_cast<const void*>(&s_find));
  e.patch_jump(0x28cc700, reinterpret_cast<const void*>(&s_scale));
  for (uint64_t rva : {0x2fb75a0ull, 0x2fb8e40ull, 0x2fb86d0ull, 0x2fb7740ull}) e.patch_jump(rva, reinterpret_cast<const void*>(&s_ignore));
  e.patch_jump(0x29ba890, reinterpret_cast<const void*>(&s_postEvent));
  e.patch_jump(0x506fbf9, reinterpret_cast<const void*>(&s_copy));
  e.patch_jump(0x29ba570, reinterpret_cast<const void*>(&s_disable));

  using FRequest = MSABI void (*)(void*, uint32_t, float, uint32_t, const char*, int32_t);
  using FSet = MSABI void (*)(void*, uint32_t, float, float, const char*, int32_t);
  using FResolve = MSABI void (*)(void*);
  using FUpdate = MSABI void (*)(void*, float);
  using FRelease = MSABI void (*)(void*);
  const auto oRequest = o.fn<FRequest>(0x2db0130);
  const auto oSet = o.fn<FSet>(0x2db0190);
  const auto oResolve = o.fn<FResolve>(0x2dafaf0);
  const auto oUpdate = o.fn<FUpdate>(0x2dade10);
  const auto oRelease = o.fn<FRelease>(0x2dada40);
  double& realDt = e.ref<double>(0xc10e700);
  double& globalD = e.ref<double>(0xc10e6a0);
  e.ref<uint64_t>(0x9fc4500) = reinterpret_cast<uint64_t>(g_tableHolder);
  put<uint64_t>(g_tableHolder, 0x20, reinterpret_cast<uint64_t>(g_table));

  alignas(16) System ps;
  alignas(16) Ramped pc, ec;
  PortSys psEnv;
  PortRamped prEnv;
  size_t resolves = 0, starts = 0, stops = 0, slowing = 0, updates = 0, blendouts = 0, disables = 0, actors = 0;

  for (int i = 0; i < n; i++) {
    W = {true /* the exe dereferences a missing owner */, r.chance(60), r.chance(70), r.f(2.0f, {0.05f, 1.0f})};
    put<uint16_t>(g_actorObj, 0x88, r.chance(50) ? 0 : uint16_t(1 + r.next() % 3));
    for (float& t : g_table) t = r.f(1.0f, {0.0f, 1.0f});
    g_ownerHandle = uint32_t(r.next());
    const double dt = r.chance(15) ? r.d(0.05) : (r.chance(60) ? 1.0 / 60 : r.d(0.1));
    realDt = dt;
    psEnv.dt = prEnv.dt = dt;
    RandomSystem(r, g_sys);
    std::memcpy(ps.b, g_sys, 0x988);
    globalD = 0.0;
    psEnv.out = 0.0;
    g_exeEvents = g_portEvents = 0;
    g_exeLog.clear();
    g_portLog.clear();
    const int which = int(r.next() % 8);
    if (std::getenv("TRACE")) std::fprintf(stderr, "case %d which %d\n", i, which);
    const char* what;
    if (which < 3) {  // the per-frame resolve, after a few requests / sets of the frame
      what = "0x2dafaf0 resolve";
      const int reqs = int(r.next() % 4);
      for (int j = 0; j < reqs; j++) {
        const uint32_t ch = r.chance(5) ? uint32_t(r.next() % 40) : uint32_t(r.next() % kChannels);
        const float sc = RandScale(r);
        const uint32_t h = uint32_t(r.next());
        const char* nm = PickName(r);
        const int32_t ty = int32_t(r.next() % 4);
        g_log = &g_exeLog;
        oRequest(g_sys, ch, sc, h, nm, ty);
        Request(ps, ch, sc, h, nm, ty);
      }
      g_log = &g_exeLog;
      oResolve(g_sys);
      g_log = &g_portLog;
      Resolve(ps, psEnv);
      resolves++;
      k.eq_u32(__builtin_bit_cast(uint64_t, psEnv.out) >> 32, __builtin_bit_cast(uint64_t, globalD) >> 32, "0xc10e6a0 high", uint64_t(i));
      k.eq_u32(uint32_t(__builtin_bit_cast(uint64_t, psEnv.out)), uint32_t(__builtin_bit_cast(uint64_t, globalD)), "0xc10e6a0 low", uint64_t(i));
    } else if (which < 5) {  // set
      what = "0x2db0190 set";
      const uint32_t ch = r.chance(5) ? uint32_t(r.next() % 40) : uint32_t(r.next() % kChannels);
      float sc = RandScale(r);
      const float rate = r.chance(50) ? -1.0f : r.f(60.0f, {0.0f, 30.0f});
      if (r.chance(25) && ch < uint32_t(kChannels)) {  // a change of exactly +-0.0001, the bitmask's thresholds
        put<float>(g_sys, System::kScale + 4 * ch, 0.0f);
        put<float>(ps.b, System::kScale + 4 * ch, 0.0f);
        const float e1 = FloatFromBits(0x38d1b717);
        sc = r.chance(50) ? e1 : -e1;
        if (r.chance(30)) sc = std::nextafter(sc, r.chance(50) ? INFINITY : -INFINITY);
      }
      const char* nm = PickName(r);
      const int32_t ty = int32_t(r.next() % 4);
      g_log = &g_exeLog;
      oSet(g_sys, ch, sc, rate, nm, ty);
      g_log = &g_portLog;
      Set(ps, ch, sc, rate, nm, ty, psEnv);
    } else {  // a ramped component's frame, or its release
      what = "0x2dade10 ramped";
      std::memset(ec.b, 0, sizeof ec.b);
      for (size_t off = 0; off < 0x90; off += 4) put<uint32_t>(ec.b, off, uint32_t(r.next()));
      put<uint32_t>(ec.b, Ramped::kHandle, uint32_t(r.next()));
      put<uint32_t>(ec.b, Ramped::kActor, uint32_t(r.next()));
      put<float>(ec.b, Ramped::kDuration, r.f(1.0f, {0.0f, 0.5f}));
      put<float>(ec.b, Ramped::kTimeScale, r.f(1.5f, {0.2f, 1.0f, 0.0f}));
      put<int32_t>(ec.b, Ramped::kChannel, r.chance(8) ? int32_t(r.next() % 40) : int32_t(r.next() % kChannels));
      put<int32_t>(ec.b, Ramped::kUnits, r.chance(60) ? 1 : int32_t(r.next() % 4));
      for (int q = 0; q < 0x18; q++) ec.b[Ramped::kName + q] = uint8_t(r.next());
      ec.b[Ramped::kName + int(r.next() % 0x18)] = 0;
      put<float>(ec.b, Ramped::kBlendIn, r.f(1.0f, {0.0f, 0.4f}));
      put<float>(ec.b, Ramped::kBlendOut, r.f(1.0f, {0.0f, 0.1f}));
      put<float>(ec.b, Ramped::kExpIn, r.chance(40) ? 0.65f : PosExp(r));
      put<float>(ec.b, Ramped::kExpOut, r.chance(40) ? 0.5f : PosExp(r));
      put<int32_t>(ec.b, Ramped::kState, r.chance(92) ? int32_t(r.next() % 4) : int32_t(r.next() % 7));
      put<float>(ec.b, Ramped::kClock, r.chance(30) ? 0.0f : r.f(1.0f, {0.0f, 0.4f, 0.5f}));
      std::memcpy(pc.b, ec.b, sizeof ec.b);
      if (which == 7) {
        what = "0x2dada40 release";
        g_log = &g_exeLog;
        oRelease(ec.b);
        RampedRelease(pc, ps);
      } else {
        const float step = float(r.chance(70) ? 1.0 / 60 : r.d(0.1));
        if (std::getenv("DBGCASE") && i == std::atoi(std::getenv("DBGCASE"))) {
          std::fprintf(stderr, "case %d step %g units %d state %d clock %g dur %g ts %g bin %g bout %g global %g realdt %g actor %d comp %d\n", i, step, get<int32_t>(ec.b, 0x58), get<int32_t>(ec.b, 0x88), get<float>(ec.b, 0x8c), get<float>(ec.b, 0x4c), get<float>(ec.b, 0x50), get<float>(ec.b, 0x78), get<float>(ec.b, 0x7c), get<float>(g_sys, 0x10), realDt, W.hasActor, W.hasComp);
        }
        g_log = &g_exeLog;
        oUpdate(ec.b, step);
        g_log = &g_portLog;
        RampedUpdate(pc, ps, step, prEnv);
        updates++;
        blendouts += !g_exeLog.empty() && std::any_of(g_exeLog.begin(), g_exeLog.end(), [](const Log& l) { return l.id == kLBlendOut; });
        disables += std::any_of(g_exeLog.begin(), g_exeLog.end(), [](const Log& l) { return l.id == kLDisable; });
        actors += std::any_of(g_exeLog.begin(), g_exeLog.end(), [](const Log& l) { return l.id == kLScale; });
      }
      k.eq_bytes({pc.b, sizeof pc.b}, {ec.b, sizeof ec.b}, "component image", uint64_t(i));
    }
    g_log = &g_exeLog;
    k.eq_bytes({ps.b, 0x988}, {g_sys, 0x988}, what, uint64_t(i));
    bool same = g_exeLog.size() == g_portLog.size();
    for (size_t j = 0; same && j < g_exeLog.size(); j++) same = g_exeLog[j] == g_portLog[j];
    k.eq_u32(same, 1, "engine calls in order", uint64_t(i));
    if (!same && k.failed < 6) {
      for (const Log& l : g_exeLog) std::fprintf(stderr, "  exe  %u %llx %llx %llx\n", l.id, (unsigned long long)l.a, (unsigned long long)l.b, (unsigned long long)l.c);
      for (const Log& l : g_portLog) std::fprintf(stderr, "  port %u %llx %llx %llx\n", l.id, (unsigned long long)l.a, (unsigned long long)l.b, (unsigned long long)l.c);
    }
    k.eq_u32(uint32_t(g_portEvents), uint32_t(g_exeEvents), "events posted", uint64_t(i));
    for (size_t j = 0; j < g_exeEvents && j < 8 && j < g_portEvents; j++) k.eq_bytes({g_evP[j], 0x140}, {g_ev[j], 0x140}, "event image", uint64_t(i));
    for (const Log& l : g_exeLog) {
      if (l.id == kLPost) {
        starts += l.a == kEventChannelStart || l.a == kEventSystemStart;
        stops += l.a == kEventChannelStop || l.a == kEventSystemStop;
        slowing += l.a == kEventSlowEntered;
      }
    }
    if ((i & 0xfffff) == 0xfffff) std::fprintf(stderr, "%d cases\n", i + 1);
  }
  std::fprintf(stderr, "%d cases: resolves %zu, ramped updates %zu (blend-out events %zu, disables %zu, actor scales %zu), start events %zu, stop events %zu, slow-entered %zu\n", n,
               resolves, updates, blendouts, disables, actors, starts, stops, slowing);
  return k.report();
}
