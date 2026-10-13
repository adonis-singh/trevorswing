// Oracle test of port/rangedtarget/aim_slots.cpp: the processor's getters 0x10ddba0 (via the pick), 0x10ddbd0, 0x10ddde0 and 0x10dd760, the aim manager's target of a pick
// type 0x10481a0 and its update 0x1049290 from Spider-Man2.exe next to the port, on random aim manager images (0xcab0 bytes) and processors. The original's callees that
// reach into the engine (the handle lookup 0x28a8970, the component lookups 0x29bea20 / 0x29bd860, the enviro participants 0xc378c0, the handle map 0x3093b20, and for the
// update the pipeline 0x10e5a40, 0x10fc750, 0x104eaa0 and the tail steps 0x1047340 / 0x104b360 / 0x104b180 / 0x104e400 / 0x104d250 / 0x104b8f0, the profile scope 0x2987820) are
// logging stubs patched into the executable; the slot lookup 0x10d2f20 runs for real. The slow motion's two image globals (the float 0x9f97430, the double 0xc10e6e8) are set
// per case. Compared: the aim image, the processor image, the results and the call logs. Usage: rangedtarget_aim_slots_oracle [cases] [seed]
#include "rt_oracle.h"

using namespace rtest;
using namespace msm2;

namespace {
constexpr int kActors = 6;
enum Tag : uint32_t { kActorOf = 1, kFind, kEnviro, kMapFind, kPipeline, kFinisher, kSlots, kSlowOk, kSlowEnd, kSlowBegin, kTailA, kTailB, kTailC };
struct Side {
  alignas(16) uint8_t aim[0xcab0];
  alignas(16) uint8_t proc[rt::kProcessorSize];
  alignas(16) uint8_t collider[0x2bbf0];
  uint8_t mapValue[0x40];
  bool mapHas[0x40];
  Log log;
} g_s[2];
alignas(16) uint8_t g_cache[2][0x300];
alignas(16) uint8_t g_actor[kActors][0x100];
alignas(16) uint8_t g_comp[0x40];
int g_actorOf[0x40];  // handle & 0x3f -> actor index + 1
bool g_enviroHas[kActors], g_enviroLists[kActors], g_slowOk;
uint64_t g_seed;

uint64_t Mix(uint64_t x) {
  x += 0x9e3779b97f4a7c15ull;
  x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
  x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
  return x ^ (x >> 31);
}
int ActorIndex(const uint8_t* a) {
  if (!a) return -1;
  for (int i = 0; i < kActors; ++i)
    if (a == g_actor[i]) return i;
  std::abort();
}
void Put(int s, uint32_t tag, uint64_t a = 0, uint64_t b = 0) {
  g_s[s].log.put(tag), g_s[s].log.put(a), g_s[s].log.put(b);
}

uint8_t* ActorOf(int s, uint32_t handle) {
  Put(s, kActorOf, handle);
  const int i = g_actorOf[handle & 0x3f];
  return handle && i ? g_actor[i - 1] : nullptr;
}
const uint8_t* MapFind(int s, const uint8_t* map, uint32_t key) {
  if (map != g_s[s].proc + 0x80) std::abort();
  Put(s, kMapFind, key);
  return g_s[s].mapHas[key & 0x3f] ? &g_s[s].mapValue[key & 0x3f] : nullptr;
}
uint8_t* FindEnviro(int s, const uint8_t* actor, const void* cls) {
  const uint32_t rva = uint32_t(uint64_t(cls) - ts::Oracle::get().exe.base);
  if (rva != 0xaeadbc0) std::abort();
  const int a = ActorIndex(actor);
  Put(s, kFind, a);
  return g_enviroHas[a] ? g_comp : nullptr;
}

MSABI uint8_t* s_actor(const uint32_t* h) { return ActorOf(0, *h); }
MSABI uint8_t* s_findSlow(uint8_t* p, const void* cls) { return FindEnviro(0, p - 0x58, cls); }
MSABI uint8_t* s_findFast(uint8_t* p, const void* cls) { return FindEnviro(0, p - 0x80, cls); }
MSABI uint8_t s_enviro(const uint8_t* comp, const uint8_t* actor) {
  if (comp != g_comp) std::abort();
  Put(0, kEnviro, ActorIndex(actor));
  return g_enviroLists[ActorIndex(actor)];
}
MSABI const uint8_t* s_mapFind(const uint8_t* map, uint32_t key) { return MapFind(0, map, key); }
MSABI void s_profile(const void*, uint64_t) {}
MSABI void s_pipeline(uint8_t* p, float dt) {
  if (p != g_s[0].proc) std::abort();
  Put(0, kPipeline, __builtin_bit_cast(uint32_t, dt));
  put<uint64_t>(p + 0x400, Mix(g_seed) ^ get<uint64_t>(p + 0x400));  // the pipeline changes the processor
}
MSABI void s_finisher(const uint8_t* object) { Put(0, kFinisher, uint64_t(object) - uint64_t(g_s[0].aim)); }
MSABI void s_slots(const uint8_t* aim, float dt) {
  if (aim != g_s[0].aim) std::abort();
  Put(0, kSlots, __builtin_bit_cast(uint32_t, dt));
  put<uint32_t>(g_s[0].aim + 0xba88 + 0x34 * (Mix(g_seed) % 25), uint32_t(Mix(g_seed + 1)));  // the slots get new handles
}
MSABI uint8_t s_slowOk(const uint8_t*) { Put(0, kSlowOk); return g_slowOk; }
MSABI void s_slowEnd(uint8_t* aim) { Put(0, kSlowEnd, get<uint32_t>(aim + 0xc9a8), get<uint32_t>(aim + 0xc9a0)); put<uint32_t>(aim + 0xc9a8, 0); }
MSABI void s_slowBegin(uint8_t* aim, uint8_t now) { Put(0, kSlowBegin, now, get<uint32_t>(aim + 0xc998)); put<uint32_t>(aim + 0xc9a8, 2); }
MSABI void s_tailA(const uint8_t*) { Put(0, kTailA); }
MSABI void s_tailB(const uint8_t*) { Put(0, kTailB); }
MSABI void s_tailC(const uint8_t*, float dt) { Put(0, kTailC, __builtin_bit_cast(uint32_t, dt)); }

struct AimEngine : rt::Engine {
  int s = 1;
  uint64_t ActorFromHandle(uint32_t h) override { return uint64_t(ActorOf(s, h)); }
  uint64_t FindComponent(uint64_t a, uint32_t cls) override {
    Put(s, kFind, ActorIndex(reinterpret_cast<const uint8_t*>(a)));
    if (cls != 0xaeadbc0) std::abort();
    return g_enviroHas[ActorIndex(reinterpret_cast<const uint8_t*>(a))] ? uint64_t(g_comp) : 0;
  }
  bool EnviroListsActor(uint64_t c, uint64_t a) override {
    Put(s, kEnviro, ActorIndex(reinterpret_cast<const uint8_t*>(a)));
    return c == uint64_t(g_comp) && g_enviroLists[ActorIndex(reinterpret_cast<const uint8_t*>(a))];
  }
  const uint8_t* HandleMapFind(const uint8_t* map, uint32_t key) override { return MapFind(s, map, key); }
  void FinisherUpdate(uint64_t o) override { Put(1, kFinisher, o - uint64_t(g_s[1].aim)); }
  void AimSlotsUpdate(uint8_t* aim, float dt) override {
    if (aim != g_s[1].aim) std::abort();
    Put(1, kSlots, __builtin_bit_cast(uint32_t, dt));
    put<uint32_t>(aim + 0xba88 + 0x34 * (Mix(g_seed) % 25), uint32_t(Mix(g_seed + 1)));
  }
  bool AimSlowStartAllowed(uint8_t*) override { Put(1, kSlowOk); return g_slowOk; }
  void AimSlowEnd(uint8_t* aim) override { Put(1, kSlowEnd, get<uint32_t>(aim + 0xc9a8), get<uint32_t>(aim + 0xc9a0)); put<uint32_t>(aim + 0xc9a8, 0); }
  void AimSlowBegin(uint8_t* aim, bool now) override { Put(1, kSlowBegin, now, get<uint32_t>(aim + 0xc998)); put<uint32_t>(aim + 0xc9a8, 2); }
  void AimTailA(uint8_t*) override { Put(1, kTailA); }
  void AimTailB(uint8_t*) override { Put(1, kTailB); }
  void AimTailC(uint8_t*, float dt) override { Put(1, kTailC, __builtin_bit_cast(uint32_t, dt)); }
  float AimTimeScale() override { return get<float>(reinterpret_cast<const uint8_t*>(ts::Oracle::get().exe.base + 0x9f97430)); }
  double RealFrameDt() override { return get<double>(reinterpret_cast<const uint8_t*>(ts::Oracle::get().exe.base + 0xc10e6e8)); }
};

void PortPipeline(uint8_t* p, float dt, rt::Engine&) {
  if (p != g_s[1].proc) std::abort();
  Put(1, kPipeline, __builtin_bit_cast(uint32_t, dt));
  put<uint64_t>(p + 0x400, Mix(g_seed) ^ get<uint64_t>(p + 0x400));
}

float OddFloat(Rng& r, float lo, float hi) { return r.f(lo, hi, 8); }
}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x28a8970, (const void*)&s_actor);
  o.exe.patch_jump(0x29bea20, (const void*)&s_findSlow);
  o.exe.patch_jump(0x29bd860, (const void*)&s_findFast);
  o.exe.patch_jump(0xc378c0, (const void*)&s_enviro);
  o.exe.patch_jump(0x3093b20, (const void*)&s_mapFind);
  o.exe.patch_jump(0x2987820, (const void*)&s_profile);
  o.exe.patch_jump(0x10e5a40, (const void*)&s_pipeline);
  o.exe.patch_jump(0x10fc750, (const void*)&s_finisher);
  o.exe.patch_jump(0x104eaa0, (const void*)&s_slots);
  o.exe.patch_jump(0x1047340, (const void*)&s_slowOk);
  o.exe.patch_jump(0x104b360, (const void*)&s_slowEnd);
  o.exe.patch_jump(0x104b180, (const void*)&s_slowBegin);
  o.exe.patch_jump(0x104e400, (const void*)&s_tailA);
  o.exe.patch_jump(0x104d250, (const void*)&s_tailB);
  o.exe.patch_jump(0x104b8f0, (const void*)&s_tailC);
  const auto original = o.fn<MSABI uint64_t (*)(const uint8_t*, uint32_t, uint8_t)>(0x10481a0);
  const auto update = o.fn<MSABI void (*)(uint8_t*, float)>(0x1049290);
  const auto record = o.fn<MSABI void (*)(const uint8_t*, float*, uint32_t)>(0x10ddbd0);
  const auto rated = o.fn<MSABI uint32_t (*)(const uint8_t*, uint32_t)>(0x10ddde0);
  const auto visible = o.fn<MSABI uint32_t (*)(const uint8_t*, uint32_t*, uint32_t)>(0x10dd760);
  const auto value = o.fn<MSABI float (*)(const uint8_t*, uint32_t)>(0x10ddb10);
  AimEngine engine;
  Tally t[6] = {{"aim target 0x10481a0"}, {"processor record 0x10ddbd0"}, {"rated types 0x10ddde0"}, {"visible candidates 0x10dd760"}, {"aim update 0x1049290"}, {"rated value 0x10ddb10"}};
  long found = 0, selected = 0, states[3] = {0, 0, 0};
  for (long i = 0; i < n; ++i) {
    g_seed = r.next();
    for (auto& a : g_actor) {
      for (size_t b = 0; b < sizeof a; b += 8) put<uint64_t>(a + b, r.next());
      put<uint16_t>(a + 0x88, r.chance(50) ? 0 : uint16_t(1 + r.u(3)));
    }
    for (int h = 0; h < 0x40; ++h) g_actorOf[h] = r.chance(70) ? 1 + int(r.u(kActors)) : 0;
    for (int a = 0; a < kActors; ++a) g_enviroHas[a] = r.chance(60), g_enviroLists[a] = r.chance(40);
    g_slowOk = r.chance(50);
    for (auto& s : g_s) {
      for (size_t b = 0; b < sizeof s.aim; b += 8) put<uint64_t>(s.aim + b, r.next());
      for (size_t b = 0; b < sizeof s.proc; b += 8) put<uint64_t>(s.proc + b, r.next());
      for (size_t b = 0; b < sizeof s.collider; b += 8) put<uint64_t>(s.collider + b, 0);
    }
    uint8_t* A = g_s[0].aim;
    // the aim manager: the small ints the logic reads get small values, the slot handles are handles of the fake actors
    put<uint32_t>(A + 0x68, r.chance(55) ? 0 : r.u(3));
    put<int32_t>(A + 0xc9e4, r.chance(40) ? -1 : int32_t(r.u(25)));
    put<uint32_t>(A + 0xc9e8, uint32_t(r.next()));
    put<uint32_t>(A + 0xca74, r.chance(60) ? 0 : r.u(3));
    A[0xca78] = uint8_t(r.chance(50));
    A[0xbbf0] = uint8_t(r.next());
    put<uint32_t>(A + 0xbbc0, r.chance(30) ? 0 : r.u(0x40));
    put<uint32_t>(A + 0xb9c4, r.chance(30) ? 0 : r.u(0x40));
    for (int sl = 0; sl < 25; ++sl) {
      put<uint32_t>(A + 0xba88 + 0x34 * sl, r.chance(25) ? 0 : r.u(0x40));
      A[0xba88 + 0x34 * sl + 0x30] = uint8_t(r.chance(40) ? 2 : r.next());
    }
    put<int32_t>(A + 0xc9a8, r.chance(15) ? int32_t(r.u(6)) : int32_t(r.u(3)));
    put<float>(A + 0xc99c, OddFloat(r, -0.5f, 3));
    put<float>(A + 0xc998, OddFloat(r, -0.5f, 3));
    put<float>(A + 0xc9a0, OddFloat(r, -0.5f, 3));
    if (r.chance(15)) put<float>(A + 0xc99c, 0.0f);
    put64(A + 0x48, g_cache[0]);
    put64(g_cache[0] + 0x138, g_s[0].proc);
    put64(g_cache[0] + 0x130, g_s[0].collider);
    put<uint64_t>(g_cache[0] + 0x1a0, uint64_t(A) + 0x123 * 8);
    std::memcpy(g_s[1].aim, A, sizeof g_s[0].aim);
    uint8_t* P = g_s[0].proc;
    for (int k = 0; k < 13; ++k) put<uint32_t>(P + 0xe3f8 + 12 * k, r.chance(25) ? 0 : r.u(0x40));
    P[0x9fe0] = uint8_t(r.chance(50) ? 0 : r.next());
    put<uint32_t>(P + 0xa064, uint32_t(r.next()));
    for (size_t o2 : {0x9fec, 0x9ff0, 0x9ff4, 0xa008, 0xa00c, 0xa010}) put<float>(P + o2, r.chance(20) ? 0.0f : r.f(-2, 2, 8));
    const uint8_t count = uint8_t(r.u(6));
    P[0x7c] = count;
    for (int k = 0; k < 8; ++k) {
      uint8_t* c = P + 0x5b0 + 0x38 * k;
      put<uint32_t>(c + 0x24, r.chance(15) ? 0 : r.u(0x40));
      put<int16_t>(c + 0x28, r.chance(25) ? int16_t(-1) : int16_t(r.u(4)));
      put<uint16_t>(c + 0x2c, uint16_t(r.next()));
      c[0x30] = uint8_t(r.chance(60) ? 2 : r.next());
    }
    for (int k = 0; k < 4; ++k) {  // the collider slots the candidates name (0x568 bytes at +0x58)
      uint8_t* slot = g_s[0].collider + 0x58 + 0x568 * k;
      put<uint32_t>(g_s[0].collider + 0x64 + 0x568 * k, r.chance(60) ? r.u(0x40) : 0);
      slot[0xd5] = uint8_t(r.chance(60)), slot[0xf5] = uint8_t(r.chance(60));
    }
    for (int k = 0; k < 8; ++k) {  // make most candidates match their slot's handle
      uint8_t* c = P + 0x5b0 + 0x38 * k;
      const int16_t slotIndex = get<int16_t>(c + 0x28);
      if (slotIndex >= 0 && r.chance(75)) put<uint32_t>(g_s[0].collider + 0x64 + 0x568 * slotIndex, get<uint32_t>(c + 0x24));
    }
    for (int h = 0; h < 0x40; ++h) {
      const bool has = r.chance(40);
      const uint8_t v = uint8_t(r.u(8));
      for (auto& s : g_s) s.mapHas[h] = has, s.mapValue[h] = v;
    }
    // the collider's own handle map (+0x2b590) is the same fake map as the processor's would be: the slot lookup by index -1 uses it
    put64(P + 0x48, g_cache[0]);
    std::memcpy(g_s[1].proc, P, sizeof g_s[0].proc);
    std::memcpy(g_s[1].collider, g_s[0].collider, sizeof g_s[0].collider);
    std::memcpy(g_cache[1], g_cache[0], sizeof g_cache[0]);
    put64(g_s[1].aim + 0x48, g_cache[1]);
    put64(g_cache[1] + 0x138, g_s[1].proc);
    put64(g_cache[1] + 0x130, g_s[1].collider);
    put<uint64_t>(g_cache[1] + 0x1a0, uint64_t(g_s[1].aim) + 0x123 * 8);
    put64(g_s[1].proc + 0x48, g_cache[1]);
    g_s[0].log.clear(), g_s[1].log.clear();
    int which = int(r.u(6));
    uint64_t want = 0, got = 0;
    float recA[6] = {}, recB[6] = {};
    uint32_t outA[40] = {}, outB[40] = {};
    for (int k = 0; k < 8; ++k) put<uint32_t>(g_s[0].proc + 0x9ab0 + 8 * k, uint32_t(r.next())), std::memcpy(g_s[1].proc + 0x9ab0 + 8 * k, g_s[0].proc + 0x9ab0 + 8 * k, 4);
    const uint32_t type = r.chance(80) ? r.u(13) : r.u(32);
    const bool check = r.chance(70);
    const uint32_t handle = r.chance(80) ? r.u(0x40) : uint32_t(r.next());
    const uint32_t max = r.u(34);
    if (which == 0) {
      want = original(g_s[0].aim, type, check);
      engine.s = 1;
      got = rt::AimTarget(g_s[1].aim, type, check, engine);
      want = ActorIndex(reinterpret_cast<uint8_t*>(want)), got = ActorIndex(reinterpret_cast<uint8_t*>(got));
      found += want != uint64_t(-1);
    } else if (which == 1) {
      record(g_s[0].proc, recA, type);
      rt::ProcessorRecord(g_s[1].proc, recB, type);
    } else if (which == 2) {
      want = rated(g_s[0].proc, handle);
      engine.s = 1;
      got = rt::RatedTypes(g_s[1].proc, handle, engine);
    } else if (which == 5) {
      const float a = value(g_s[0].proc, handle);
      engine.s = 1;
      const float b = rt::RatedValue(g_s[1].proc, handle, engine);
      want = __builtin_bit_cast(uint32_t, a), got = __builtin_bit_cast(uint32_t, b);
    } else if (which == 3) {
      want = visible(g_s[0].proc, outA, max);
      engine.s = 1;
      got = rt::VisibleCandidates(g_s[1].proc, outB, max, engine);
    } else {
      float dt = r.chance(8) ? r.f(-1, 1, 30) : r.chance(20) ? 0.0f : r.uni(0, 0.2f);
      o.exe.ref<float>(0x9f97430) = r.chance(70) ? r.uni(0.05f, 1.0f) : r.f(-1, 2, 30);
      o.exe.ref<double>(0xc10e6e8) = r.chance(50) ? double(r.uni(0.001f, 0.1f)) : double(r.f(-1, 1, 20));
      update(g_s[0].aim, dt);
      engine.s = 1;
      rt::AimUpdate(g_s[1].aim, dt, engine, PortPipeline);
      const int32_t sel = get<int32_t>(g_s[0].aim + 0xc9e4);
      selected += sel >= 0;
      states[std::min<uint32_t>(get<uint32_t>(A + 0xc9a8), 2)]++;
    }
    for (auto& side : g_s) put<uint64_t>(side.aim + 0x48, 0), put<uint64_t>(side.proc + 0x48, 0);  // each side's own cache pointer
    ++t[which].cases, t[which].checks += 5;
    const bool bad = want != got || std::memcmp(recA, recB, sizeof recA) || std::memcmp(outA, outB, sizeof outA) ||
                     std::memcmp(g_s[0].aim, g_s[1].aim, sizeof g_s[0].aim) || std::memcmp(g_s[0].proc, g_s[1].proc, sizeof g_s[0].proc) || g_s[0].log.v != g_s[1].log.v;
    if (bad) {
      ++t[which].bad;
      if (t[which].shown++ < 4) {
        std::fprintf(stderr, "%s case %ld: ret orig %llx port %llx\n", t[which].name, i, (unsigned long long)want, (unsigned long long)got);
        int budget = 8;
        DiffReport("aim", g_s[0].aim, g_s[1].aim, sizeof g_s[0].aim, &budget);
        DiffReport("proc", g_s[0].proc, g_s[1].proc, sizeof g_s[0].proc, &budget);
        if (std::memcmp(recA, recB, sizeof recA)) std::fprintf(stderr, "  record differs\n");
        if (g_s[0].log.v != g_s[1].log.v) std::fprintf(stderr, "  logs differ (%zu vs %zu bytes)\n", g_s[0].log.v.size(), g_s[1].log.v.size());
      }
    }
  }
  long bad = 0;
  for (auto& x : t) x.report(), bad += x.bad;
  std::printf("  %ld targets found, %ld updates selected a slot; update states at the start: %ld idle %ld delaying %ld running\n", found, selected, states[0], states[1], states[2]);
  return bad ? 1 : 0;
}
