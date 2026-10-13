// Oracle test of port/timescale/hero_timescale.cpp against Spider-Man2.exe on random images: HeroTimeScaleManager's start 0x1100b70, stop
// 0x11006d0 (LinearStep 0x424bc0 real), test 0x1100990 and update 0x1100c90 (0x11006d0, the channel read 0x2daf300, the prius' defaults
// 0x3823f50 and the component's set 0x33684a0 real); the melee system's air assist 0x10b9400 with 0x10b95e0 and its end 0x10b6c30 (the manager's
// functions real); ActorTimeScaleMatchRealTime's scale vf10 0x33682a0 and update 0x3367fc0 with the actor's 0x28a6230 real.
// Compared: the manager's 0x230 bytes, the melee system's three words, the component's 0x68 bytes, the actor's requested scale, flag and the
// queue's count, each function's result, and the ordered log of engine calls with their arguments.
// Stubbed (logged): the target lookup 0x28b6720, the component's lookup 0x29bd7b0, creation 0x28a42c0 (the prius' fields) and removal 0x29bd730,
// the prius' destructor 0x3823fb0, the system's clear 0x2daf240 and set 0x2db0190 (port/timescale's own oracle has that), the config's accessor
// 0x107ddc0, the component's disable 0x29ba570.
// Usage: hero_timescale_oracle <recordings dir> <test set file> [cases per part] [seed]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/hero_timescale.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::timescale;

#define MSABI __attribute__((ms_abi))

namespace {

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed ^ 0x632be59bd9b4e019ull) {}  // not a multiple of the step: two seeds are two streams, not one shifted
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  bool chance(int pct) { return int(next() % 100) < pct; }
  float uni(float a, float b) { return a + (b - a) * float(double(next() >> 40) * 0x1p-24); }
  // A float with the values the code branches on: 0, NaN, infinities, the given edges and their neighbours.
  float f(float scale, std::initializer_list<float> edges = {}) {
    const uint64_t k = next() % 40;
    if (k < 2) return 0.0f;
    if (k == 2) return -0.0f;
    if (k == 3) return __builtin_bit_cast(float, 0x7fc00000u);
    if (k == 4) return chance(50) ? INFINITY : -INFINITY;
    if (k < 20 && edges.size()) {
      const float e = edges.begin()[next() % edges.size()];
      const int d = int(next() % 3) - 1;
      return d == 0 ? e : std::nextafter(e, d > 0 ? INFINITY : -INFINITY);
    }
    return uni(-scale, scale);
  }
};

template <class T> void put(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
template <class T> T get(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}
uint32_t bits(float f) { return __builtin_bit_cast(uint32_t, f); }

struct Log {
  uint32_t id;
  uint64_t a, b, c;
  bool operator==(const Log& o) const { return id == o.id && a == o.a && b == o.b && c == o.c; }
};
std::vector<Log> g_exeLog, g_portLog;
std::vector<Log>* g_log = &g_exeLog;
enum : uint32_t { kLTarget, kLMatchFind, kLCreate, kLRemove, kLClear, kLSet, kLDisable, kLPost };
void L(uint32_t id, uint64_t a = 0, uint64_t b = 0, uint64_t c = 0) { g_log->push_back({id, a, b, c}); }

uint8_t* g_sys;
alignas(16) uint8_t g_mgr[0x230], g_actor[0x100], g_cache[0x400], g_user[0x200], g_target[0x40], g_comp[0x80], g_melee[0x200], g_holder[0x100],
    g_config[0x1000], g_match[0x80], g_queue[0x100];
struct World {
  bool target, targetBit, comp;
  uint32_t handle;
} W;

MSABI void* s_target(void*, uint32_t h) {
  L(kLTarget, h);
  return W.target ? g_target : nullptr;
}
MSABI void* s_matchFind(const uint8_t* handle) {
  L(kLMatchFind, uint64_t(handle - g_mgr));
  return W.comp ? g_comp : nullptr;
}
MSABI void* s_create(void* actor, void*, const uint8_t* prius) {
  L(kLCreate, get<uint32_t>(prius, 0x10), prius[0x14], (uint64_t(get<uint32_t>(prius, 8)) << 32) | get<uint32_t>(prius, 0xc));
  (void)actor;
  put<uint32_t>(g_comp, 0x1c, W.handle);
  return g_comp;
}
MSABI void s_remove(const uint8_t* handle) { L(kLRemove, uint64_t(handle - g_mgr)); }
MSABI void s_ignore() {}
MSABI void s_clear(void*, uint32_t c) { L(kLClear, c); }
MSABI void s_set(void*, uint32_t c, float scale, float rate, const char* name, int32_t type) {
  L(kLSet, c, (uint64_t(bits(scale)) << 32) | bits(rate), (uint64_t(name != nullptr) << 32) | uint32_t(type));
}
MSABI void* s_config(void*) { return g_config; }
// The watcher's event: 0x29ba730(manager, &out) gives the sender handle, 0x2a3eea0(0xbb51c20, hash, sender, ...) the event buffer the caller fills.
alignas(16) uint8_t g_evExe[32][0x200], g_evPort[32][0x200];
size_t g_nExe = 0, g_nPort = 0;
uint32_t g_sender = 0;
MSABI uint32_t* s_sender(void*, uint32_t*) { return &g_sender; }
MSABI uint8_t* s_post(void*, uint32_t hash, uint32_t sender) {
  L(kLPost, hash, sender);
  std::memset(g_evExe[g_nExe & 31], 0, 0x200);
  return g_evExe[g_nExe++ & 31];
}
MSABI void s_disable(void*, int) { L(kLDisable); }

struct PortEnv : HeroManagerEnv {
  double simDt = 0;
  float compScale = 0;
  uint8_t compFlag = 0;
  float ActorScale() override { return get<float>(g_actor, 0x90); }
  double SimDt() override { return simDt; }
  bool Target3Gone(uint32_t h) override {
    L(kLTarget, h);
    return !W.target || W.targetBit;
  }
  uint8_t UserFlags() override { return g_user[0x16c]; }
  bool MatchSet(float hero, bool one) override {
    L(kLMatchFind, HeroManager::kMatch);
    if (!W.comp) return false;
    compScale = hero, compFlag = one;
    return true;
  }
  uint32_t MatchCreate(float hero, bool one) override {
    L(kLCreate, bits(hero), one, (uint64_t(0xbf800000u) << 32) | 0u);
    compScale = hero, compFlag = one;
    return W.handle;
  }
  void MatchRemove() override { L(kLRemove, HeroManager::kMatch); }
  void ChannelClear(uint32_t c) override { L(kLClear, c); }
  void ChannelSet(uint32_t c, float scale, int32_t type) override { L(kLSet, c, (uint64_t(bits(scale)) << 32) | 0xbf800000u, uint32_t(type)); }
};
struct PortChannels : ChannelEnv {
  void Post(uint32_t hash, uint32_t channel) override {
    L(kLPost, hash, g_sender);
    uint8_t* e = g_evPort[g_nPort++ & 31];
    std::memset(e, 0, 0x200);
    put<uint32_t>(e, 0x138, channel);
    put<uint64_t>(e, 8, get<uint64_t>(e, 8) | 0x200);
    put<uint64_t>(e, 0x18, get<uint64_t>(e, 0x18) | 0x200);
  }
};

float Time(Rng& r) { return r.f(1.0f, {0.0f, 0.1f, 0.35f, 1.0f / 60, 0.0001f, -0.0001f}); }
float Scale(Rng& r) { return r.chance(30) ? 1.0f : r.f(2.0f, {0.0f, 0.5f, 0.85f, 1.0f}); }

void RandomManager(Rng& r, uint8_t* m) {
  for (size_t i = 0; i < 0x230; i += 4) put<uint32_t>(m, i, uint32_t(r.next()));
  put<uint64_t>(m, 0x10, reinterpret_cast<uint64_t>(g_actor));
  put<uint64_t>(m, 0x228, reinterpret_cast<uint64_t>(g_cache));
  put<uint32_t>(m, HeroManager::kMatch, r.chance(40) ? 0u : uint32_t(r.next()));
  put<int32_t>(m, HeroManager::kChannel, r.chance(40) ? -1 : int32_t(r.next() % 28));
  for (int i = 0; i < kHeroRecords; i++) {
    uint8_t* rec = m + HeroManager::kRecords + HeroManager::kRecordSize * i;
    put<float>(rec, HeroManager::kHero, Scale(r));
    put<float>(rec, HeroManager::kWorld, Scale(r));
    put<float>(rec, HeroManager::kStartHero, Scale(r));
    put<float>(rec, HeroManager::kStartWorld, Scale(r));
    const float bi = Time(r), bo = Time(r);
    put<float>(rec, HeroManager::kDuration, r.chance(25) ? 0.0f : Time(r));
    put<float>(rec, HeroManager::kBlendIn, bi);
    put<float>(rec, HeroManager::kBlendOut, bo);
    // The time left: often inside the blend, at its ends or equal to it (the inline LinearStep's thresholds).
    const uint64_t k = r.next() % 8;
    put<float>(rec, HeroManager::kLeft, k == 0 ? 0.0f : k == 1 ? bi : k == 2 ? bo : k == 3 ? r.uni(0.0f, 1.0f) * bi : k == 4 ? r.uni(0.0f, 1.0f) * bo : Time(r));
    put<int32_t>(rec, HeroManager::kRecChannel, r.chance(8) ? -int32_t(r.next() % 3) - 1 : r.chance(5) ? int32_t(28 + r.next() % 36) : int32_t(r.next() % 28));
    rec[HeroManager::kFlags] = uint8_t(r.next() & 0xf7) | (r.chance(45) ? 8 : 0);
  }
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"hero_timescale_oracle"};
  Rng r(argc > 4 ? uint64_t(std::atoll(argv[4])) : 1);
  const auto& e = o.exe;
  g_sys = reinterpret_cast<uint8_t*>(e.base + 0x9f97420);
  e.patch_jump(0x28b6720, reinterpret_cast<const void*>(&s_target));
  e.patch_jump(0x29bd7b0, reinterpret_cast<const void*>(&s_matchFind));
  e.patch_jump(0x28a42c0, reinterpret_cast<const void*>(&s_create));
  e.patch_jump(0x29bd730, reinterpret_cast<const void*>(&s_remove));
  e.patch_jump(0x3823fb0, reinterpret_cast<const void*>(&s_ignore));
  e.patch_jump(0x2daf240, reinterpret_cast<const void*>(&s_clear));
  e.patch_jump(0x2db0190, reinterpret_cast<const void*>(&s_set));
  e.patch_jump(0x107ddc0, reinterpret_cast<const void*>(&s_config));
  e.patch_jump(0x29ba570, reinterpret_cast<const void*>(&s_disable));
  e.patch_jump(0x29ba730, reinterpret_cast<const void*>(&s_sender));
  e.patch_jump(0x2a3eea0, reinterpret_cast<const void*>(&s_post));
  double& simDt = e.ref<double>(0xc10e6e8);
  double& globalD = e.ref<double>(0xc10e6a0);
  e.ref<uint64_t>(0xc0bec88) = reinterpret_cast<uint64_t>(g_queue);
  int32_t& queued = e.ref<int32_t>(0xc0bec90);
  put<uint64_t>(g_cache, 0x1f0, reinterpret_cast<uint64_t>(g_user));
  put<uint64_t>(g_melee, 0x48, reinterpret_cast<uint64_t>(g_holder));
  put<uint64_t>(g_holder, 0x80, reinterpret_cast<uint64_t>(g_config));  // any non-null holder: 0x107ddc0 is stubbed
  put<uint64_t>(g_holder, 0xb0, reinterpret_cast<uint64_t>(g_mgr));
  put<uint64_t>(g_match, 0, e.base + 0x83ad708);                        // ActorTimeScaleMatchRealTime's vtable: the update calls vf10
  put<uint64_t>(g_match, 0x10, reinterpret_cast<uint64_t>(g_actor));

  using FStart = MSABI void (*)(void*, const void*);
  using FStop = MSABI void (*)(void*, uint32_t, float);
  using FRunning = MSABI bool (*)(void*, uint32_t);
  using FUpdate = MSABI void (*)(void*, float);
  using FAssist = MSABI void (*)(void*, int32_t, float);
  using FEnd = MSABI void (*)(void*);
  using FScale = MSABI float (*)(void*);
  const auto oStart = o.fn<FStart>(0x1100b70);
  const auto oStop = o.fn<FStop>(0x11006d0);
  const auto oRunning = o.fn<FRunning>(0x1100990);
  const auto oUpdate = o.fn<FUpdate>(0x1100c90);
  const auto oAssist = o.fn<FAssist>(0x10b9400);
  const auto oEnd = o.fn<FEnd>(0x10b6c30);
  const auto oScale = o.fn<FScale>(0x33682a0);
  const auto oMatch = o.fn<FUpdate>(0x3367fc0);
  const auto oWatch = o.fn<FEnd>(0x11009b0);

  alignas(16) HeroManager pm;
  alignas(16) System ps;
  PortEnv env;
  size_t expired = 0, ended = 0, blendingOut = 0, external = 0, last = 0, created = 0, removed = 0, sets = 0, clears = 0, target3 = 0, atEdge = 0;
  size_t assistStarts = 0, assistOff = 0, matchDisable = 0, matchBlend = 0, actorSet = 0, actorEdge = 0, falls = 0, rises = 0, resets = 0, nans = 0;
  PortChannels pcEnv;

  for (int part = 0; part < 6; part++) {
    for (int i = 0; i < n; i++) {
      const uint64_t id = uint64_t(part) * 100000000ull + uint64_t(i);
      RandomManager(r, g_mgr);
      std::memcpy(pm.b, g_mgr, sizeof g_mgr);
      const float global = r.chance(35) ? 1.0f : r.f(1.5f, {0.0f, 0.5f, 1.0f});
      put<float>(g_sys, System::kGlobal, global);
      for (int c = 0; c < kChannels; c++) put<float>(g_sys, System::kScale + 4 * size_t(c), r.chance(70) ? 1.0f : r.f(1.5f, {1.0f, 0.2f}));
      std::memcpy(ps.b, g_sys, 0x988);
      put<float>(g_actor, 0x90, r.chance(40) ? 1.0f : r.f(2.0f, {1.0f, 1.7f, 0.0f}));
      g_user[0x16c] = uint8_t(r.next());
      W = {r.chance(70), r.chance(40), r.chance(60), uint32_t(r.next())};
      put<uint32_t>(g_target, 4, (uint32_t(r.next()) & ~(1u << 21)) | (W.targetBit ? 1u << 21 : 0u));
      std::memset(g_comp, 0xee, sizeof g_comp);
      env.compScale = get<float>(g_comp, 0x60);
      env.compFlag = g_comp[0x64];
      const double sd = r.chance(60) ? 1.0 / 60 : double(r.f(0.1f, {0.0f, 1.0f / 60}));
      simDt = env.simDt = sd;
      g_exeLog.clear();
      g_portLog.clear();
      const char* what = "";
      if (part == 0) {  // the update
        what = "0x1100c90 update";
        // A dt equal to a record's duration or blend time left, as often as a random one.
        float dt = r.chance(50) ? 1.0f / 60 : Time(r);
        if (r.chance(20)) dt = get<float>(g_mgr, HeroManager::kRecords + HeroManager::kRecordSize * (r.next() % 6) + HeroManager::kDuration), atEdge++;
        if (r.chance(15) && global > 0.0f) {  // the real dt equal to a blend's time left
          const float left = get<float>(g_mgr, HeroManager::kRecords + HeroManager::kRecordSize * (r.next() % 6) + HeroManager::kLeft);
          simDt = env.simDt = double(left) * double(global);
          atEdge++;
        }
        uint8_t before[6], dur0[6];
        for (int q = 0; q < 6; q++) {
          before[q] = g_mgr[HeroManager::kRecords + HeroManager::kRecordSize * q + HeroManager::kFlags];
          dur0[q] = get<float>(g_mgr, HeroManager::kRecords + HeroManager::kRecordSize * q + HeroManager::kDuration) > 0.0f;
        }
        alignas(16) uint8_t dbg[0x230];
        std::memcpy(dbg, g_mgr, sizeof dbg);
        g_log = &g_exeLog;
        oUpdate(g_mgr, dt);
        g_log = &g_portLog;
        HeroUpdate(pm, ps, dt, env);
        if (std::getenv("DBGCASE") && i == std::atoi(std::getenv("DBGCASE"))) {
          std::fprintf(stderr, "dt %g simDt %g global %g actor %g user %#x\n", dt, env.simDt, global, get<float>(g_actor, 0x90), g_user[0x16c]);
          for (int q = 0; q < 6; q++) {
            const size_t ro = HeroManager::kRecords + HeroManager::kRecordSize * q;
            for (const uint8_t* b : {dbg, g_mgr, pm.b}) {
              std::fprintf(stderr, "  rec %d:", q);
              for (size_t w = 0; w < 0x20; w += 4) std::fprintf(stderr, " %g", get<float>(b, ro + w));
              std::fprintf(stderr, " ch %d flags %#x\n", get<int32_t>(b, ro + 0x20), b[ro + 0x24]);
            }
          }
        }
        for (int q = 0; q < 6; q++) {
          const uint8_t after = g_mgr[HeroManager::kRecords + HeroManager::kRecordSize * q + HeroManager::kFlags];
          if ((before[q] & 8) && !(after & 8)) ended++;
          if ((before[q] & 8) && !(before[q] & 1) && (after & 1)) expired += dur0[q];
          if ((before[q] & 9) == 9) blendingOut++;
          if ((before[q] & 0xc) == 0xc) external++;
        }
        last += (before[5] & 8) != 0;
        for (const Log& l : g_exeLog) {
          created += l.id == kLCreate;
          removed += l.id == kLRemove;
          sets += l.id == kLSet;
          clears += l.id == kLClear;
          target3 += l.id == kLTarget;
        }
        if (W.comp || std::any_of(g_exeLog.begin(), g_exeLog.end(), [](const Log& l) { return l.id == kLCreate; })) {
          k.eq_u32(bits(env.compScale), get<uint32_t>(g_comp, 0x60), "the component's scale", id);
          k.eq_u32(env.compFlag, g_comp[0x64], "the component's flag", id);
        }
      } else if (part == 1) {  // start, stop, the test
        const uint64_t which = r.next() % 3;
        if (which == 0) {
          what = "0x1100b70 start";
          alignas(8) uint8_t req[0x20];
          for (size_t q = 0; q < 0x20; q += 4) put<uint32_t>(req, q, uint32_t(r.next()));
          HeroRequest pr;
          pr.record = r.chance(90) ? int32_t(r.next() % 6) : int32_t(r.next() % 12) - 3;
          pr.hero = Scale(r), pr.world = Scale(r), pr.duration = Time(r), pr.blendIn = Time(r), pr.blendOut = Time(r);
          pr.channel = int32_t(r.next() % 28);
          pr.flag2 = uint8_t(r.next()), pr.allowExternal = uint8_t(r.next());
          put<int32_t>(req, 0, pr.record), put<float>(req, 4, pr.hero), put<float>(req, 8, pr.world), put<float>(req, 0xc, pr.duration);
          put<float>(req, 0x10, pr.blendIn), put<float>(req, 0x14, pr.blendOut), put<int32_t>(req, 0x18, pr.channel);
          req[0x1c] = pr.flag2, req[0x1d] = pr.allowExternal;
          oStart(g_mgr, req);
          HeroStart(pm, pr, ps, env);
        } else if (which == 1) {
          what = "0x11006d0 stop";
          const uint32_t rec = r.chance(90) ? uint32_t(r.next() % 6) : uint32_t(r.next() % 12) - 3u;
          const float t = r.chance(40) ? -1.0f : Time(r);
          oStop(g_mgr, rec, t);
          HeroStop(pm, rec, t);
        } else {
          what = "0x1100990 test";
          const uint32_t rec = r.chance(90) ? uint32_t(r.next() % 6) : uint32_t(r.next() % 12) - 3u;
          k.eq_u32(HeroRunning(pm, rec), oRunning(g_mgr, rec), what, id);
        }
      } else if (part == 5) {  // the channel watcher
        what = "0x11009b0 channel watcher";
        for (int c = 0; c < kChannels; c++) {
          uint8_t* w = g_mgr + kWatchBase + 8 * size_t(c);
          const float v = get<float>(g_sys, System::kScale + 4 * size_t(c));
          const uint64_t q = r.next() % 10;
          put<float>(w, 0, q < 3 ? v : q == 3 ? 1.0f : q == 4 ? std::nextafter(v, INFINITY) : q == 5 ? std::nextafter(v, -INFINITY) : q == 6 ? __builtin_bit_cast(float, 0x7fc00000u) : Scale(r));
          w[4] = r.chance(40) ? 0 : uint8_t(1 + r.next() % 255);
          w[5] = r.chance(40) ? 0 : uint8_t(1 + r.next() % 255);
        }
        std::memcpy(pm.b, g_mgr, sizeof g_mgr);
        g_nExe = g_nPort = 0;
        g_sender = uint32_t(r.next());
        g_log = &g_exeLog;
        oWatch(g_mgr);
        g_log = &g_portLog;
        HeroChannelEvents(pm, ps, pcEnv);
        k.eq_u32(uint32_t(g_nPort), uint32_t(g_nExe), "the events posted", id);
        for (size_t q = 0; q < g_nExe && q < 32; q++) k.eq_bytes({g_evPort[q], 0x200}, {g_evExe[q], 0x200}, "an event's buffer", id);
        for (const Log& l : g_exeLog) falls += l.a == kEventScaleFalls, rises += l.a == kEventScaleRises;
        for (int c = 0; c < kChannels; c++) {
          resets += get<float>(g_sys, System::kScale + 4 * size_t(c)) == 1.0f;
          nans += get<float>(g_sys, System::kScale + 4 * size_t(c)) != get<float>(g_sys, System::kScale + 4 * size_t(c));
        }
      } else if (part == 2) {  // the air assist
        what = "0x10b9400 air assist";
        for (size_t q = 0; q < sizeof g_config; q += 4) put<uint32_t>(g_config, q, uint32_t(r.next()));
        AirAssist a;
        a.kind = int32_t(r.next());
        a.delay = Time(r);
        a.flags140 = uint8_t(r.next());
        put<int32_t>(g_melee, 0x128, a.kind), put<float>(g_melee, 0x12c, a.delay);
        g_melee[0x140] = a.flags140;
        const int32_t kind = r.chance(90) ? int32_t(r.next() % 6) : int32_t(r.next());
        int32_t channel;
        const size_t off = AirAssistOffset(kind, &channel);
        g_config[off + 8] = r.chance(70) ? uint8_t(1 + r.next() % 255) : 0;
        put<float>(g_config, off + 0xc, Scale(r)), put<float>(g_config, off + 0x10, Scale(r));
        for (size_t q = 0x14; q < 0x20; q += 4) put<float>(g_config, off + q, Time(r));
        if (r.chance(50)) {
          const float delay = r.chance(50) ? -1.0f : Time(r);
          oAssist(g_melee, kind, delay);
          AirAssistStart(a, kind, delay, g_config, pm, ps, env);
          assistStarts += (g_melee[0x140] & 0x20) && g_config[off + 8];
        } else {
          what = "0x10b6c30 air assist end";
          oEnd(g_melee);
          AirAssistEnd(a, pm);
          assistOff++;
        }
        k.eq_u32(uint32_t(a.kind), get<uint32_t>(g_melee, 0x128), "the air assist's kind", id);
        k.eq_u32(bits(a.delay), get<uint32_t>(g_melee, 0x12c), "the air assist's delay", id);
        k.eq_u32(a.flags140, g_melee[0x140], "the air assist's flags", id);
      } else {  // the match component: its scale (3), its update with the actor's set (4)
        for (size_t q = 0x18; q < 0x68; q += 4) put<uint32_t>(g_match, q, uint32_t(r.next()));
        put<float>(g_match, Match::kMaxTime, r.chance(40) ? -1.0f : Time(r));
        const float bo = Time(r);
        put<float>(g_match, Match::kBlendOut, bo);
        put<float>(g_match, Match::kBlendLeft, r.chance(40) ? r.uni(0.0f, 1.0f) * bo : Time(r));
        g_match[Match::kBlendingOut] = r.chance(50) ? 0 : uint8_t(r.next());
        put<float>(g_match, Match::kScale, Scale(r));
        g_match[Match::kAtLeastOne] = r.chance(50) ? 0 : uint8_t(r.next());
        alignas(16) Match pc;
        std::memcpy(pc.b, g_match, 0x68);
        const double gd = r.chance(30) ? 1.0 : double(r.f(1.5f, {0.0f, 0.5f, 1.0f}));
        globalD = gd;
        if (part == 3) {
          what = "0x33682a0 match scale";
          k.eq_u32(bits(MatchScale(pc, gd)), bits(oScale(g_match)), what, id);
        } else {
          what = "0x3367fc0 match update";
          float dt = r.chance(50) ? 1.0f / 60 : Time(r);
          if (r.chance(15)) dt = get<float>(g_match, r.chance(50) ? Match::kMaxTime : Match::kBlendLeft);
          float requested = r.chance(40) ? 1.0f : Scale(r);
          if (r.chance(25)) {  // the actor's scale 0.0001 from the new one, the set's threshold, and its neighbours
            alignas(16) Match probe = pc;
            bool d;
            const float v = MatchUpdate(probe, gd, dt, &d);
            const float e1 = __builtin_bit_cast(float, 0x38d1b717u);
            requested = r.chance(50) ? v + e1 : v - e1;
            if (r.chance(40)) requested = std::nextafter(requested, r.chance(50) ? INFINITY : -INFINITY);
            actorEdge += std::fabs(requested - v) == e1;
          }
          put<float>(g_actor, 0x94, requested);
          const uint32_t flags = uint32_t(r.next());
          put<uint32_t>(g_actor, 0x10, flags);
          put<uint32_t>(g_actor, 0xc, uint32_t(r.next()));
          queued = 0;
          g_log = &g_exeLog;
          oMatch(g_match, dt);
          g_log = &g_portLog;
          bool disable;
          const float v = MatchUpdate(pc, gd, dt, &disable);
          if (disable) L(kLDisable), matchDisable++;
          matchBlend += g_match[Match::kBlendingOut] != 0;
          const bool changed = SetActorTimeScale(&requested, v);
          actorSet += changed;
          k.eq_u32(bits(requested), get<uint32_t>(g_actor, 0x94), "the actor's requested scale", id);
          k.eq_u32(uint32_t(changed && !(flags & 0x4000)), uint32_t(queued), "the actor queued", id);
          k.eq_u32(changed ? flags | 0x4000 : flags, get<uint32_t>(g_actor, 0x10), "the actor's flags", id);
        }
        k.eq_bytes({pc.b, 0x68}, {g_match, 0x68}, what, id);
      }
      g_log = &g_exeLog;
      k.eq_bytes({pm.b, sizeof pm.b}, {g_mgr, sizeof g_mgr}, what, id);
      bool same = g_exeLog.size() == g_portLog.size();
      for (size_t j = 0; same && j < g_exeLog.size(); j++) same = g_exeLog[j] == g_portLog[j];
      k.eq_u32(same, 1, "engine calls in order", id);
      if (!same && k.failed < 6) {
        std::fprintf(stderr, "%s case %llu\n", what, (unsigned long long)id);
        for (const Log& l : g_exeLog) std::fprintf(stderr, "  exe  %u %llx %llx %llx\n", l.id, (unsigned long long)l.a, (unsigned long long)l.b, (unsigned long long)l.c);
        for (const Log& l : g_portLog) std::fprintf(stderr, "  port %u %llx %llx %llx\n", l.id, (unsigned long long)l.a, (unsigned long long)l.b, (unsigned long long)l.c);
      }
    }
  }
  std::fprintf(stderr, "channel watcher: %zu falls announced, %zu rises, %zu channels at 1.0, %zu NaN scales\n", falls, rises, resets, nans);
  std::fprintf(stderr,
               "%d cases a part. update: a duration ended %zu, a record ended %zu, blending out %zu, the external scale allowed %zu, record 5 running %zu, a dt at a "
               "threshold %zu, component created %zu, removed %zu, channel set %zu, cleared %zu, record 3's target asked %zu; air assist started %zu, ended %zu; "
               "match: blending out %zu, disabled %zu, the actor's scale changed %zu, 0.0001 from the new one %zu\n",
               n, expired, ended, blendingOut, external, last, atEdge, created, removed, sets, clears, target3, assistStarts, assistOff, matchBlend, matchDisable, actorSet, actorEdge);
  return k.report();
}
